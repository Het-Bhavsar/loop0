import 'dart:async';
import 'dart:math' as math;

import 'package:flutter/services.dart' show Uint8List;
import 'package:flutter/widgets.dart';
import 'package:loop0/loop0.dart';

import 'exports.dart';
import 'history.dart';
import 'phone.dart';
import 'radio.dart';
import 'store.dart';
import 'update_model.dart';

enum LinkState { none, connecting, connected, waiting }

enum OxygenStep { ready, measuring, done, problem }

enum EcgStep { ready, check, touch, recording, done, charging, problem }

/// The phone and the band disagree about the time by more than ten minutes, and nobody but the person can say which one is right.
class ClockQuestion {
  const ClockQuestion({required this.phone, required this.other, required this.fromBand});
  final int phone, other;

  /// false: the band does not know the time either, but the phone already has minutes later than its own clock
  final bool fromBand;
}

/// The last five seconds of the pulse signal, for the wave on Body.
class Live extends ChangeNotifier {
  bool _closed = false;
  static const int length = 125;
  final List<double> wave = [];
  Vitals? vitals;

  void sample(int counts) {
    wave.add(-counts.toDouble()); // more blood, less light
    if (wave.length > length) wave.removeAt(0);
    notifyListeners();
  }

  void value(Vitals v) {
    vitals = v;
    notifyListeners();
  }

  void clear() {
    if (_closed) return;
    wave.clear();
    vitals = null;
    notifyListeners();
  }

  @override
  void dispose() {
    _closed = true;
    super.dispose();
  }
}

class AppModel extends ChangeNotifier {
  AppModel({
    required this.radio,
    required this.store,
    DateTime Function()? clock,
    this.retry = const Duration(seconds: 4),
    this.ecgLimit = const Duration(seconds: 50),
    this.oxygenLimit = const Duration(seconds: 60),
    this.awake = keepScreenOn,
    this.demo = false,
    this.onSwitch,
    Future<Uint8List?> Function()? firmware,
  }) : clock = clock ?? DateTime.now {
    update = UpdateModel(this, firmware ?? firmwareInApp);
    _rebuild();
  }

  /// Longest time for a whole reading, the wait for the finger included. After that the band has gone silent.
  final Duration ecgLimit, oxygenLimit;

  /// Keeps the screen of the phone on, or lets it go dark again.
  final void Function(bool on) awake;
  late final UpdateModel update;

  final BandRadio radio;
  final Store store;
  final DateTime Function() clock;
  final Duration retry;

  /// true for the made-up band that is built into the app
  final bool demo;

  /// goes to the made-up band, or back to a real one
  final void Function(bool demo)? onSwitch;
  final Live live = Live();

  LinkState link = LinkState.none;
  RadioState radioState = RadioState.ready;
  Info? info;

  /// (minutes done, minutes to come) while the log is downloading
  (int, int)? syncing;

  /// one sentence for the Band screen when something is wrong
  String? problem;
  late History history;

  Band? _band;
  StreamSubscription<BandEvent>? _events;
  Timer? _every;
  bool _away = false, _closed = false, _wantLive = false;
  int _round = 0;

  /// The band speaks an older protocol than this app. It can only be updated.
  bool outdated = false;

  bool get ecgRuns => ecgStep == EcgStep.check || ecgStep == EcgStep.touch || ecgStep == EcgStep.recording;
  bool get reading => ecgRuns || oxygenStep == OxygenStep.measuring;

  bool _awake = false;
  @override
  void notifyListeners() {
    // a locked phone stops the app: that would end a reading, and hold up a long download or an update
    final on = !_closed && !_away && (reading || update.running || (syncing?.$2 ?? 0) > 180);
    if (on != _awake) awake(_awake = on);
    if (!_closed) super.notifyListeners();
  }

  void changed() => notifyListeners();

  // ---- what is stored

  String? get bandId => store.settings['band'] as String?;
  bool get hasBand => bandId != null;
  DateTime? get syncedAt => store.settings['synced'] is int ? at(store.settings['synced']! as int) : null;
  int? get battery => info?.batteryPct ?? store.settings['battery'] as int?;
  Goals get goals =>
      Goals(need: store.settings['need'] as int? ?? 465, highest: store.settings['highest'] as int? ?? 190, steps: store.settings['steps'] as int? ?? 8000);
  bool get alarmOn => store.settings['alarmOn'] == true;

  /// minutes after midnight
  int get alarmMinute => store.settings['alarm'] as int? ?? 405;

  DayView get today => history.dayView(dayOf(clock()));
  bool get charging => (info?.flags ?? 0) & Flag.charging != 0;
  bool get simulated => info != null ? info!.flags & Flag.simulated != 0 : today.simulated;

  void _rebuild() => history = History(store.minutes, goals, zone: store.zoneAt);

  Future<void> setGoals({int? need, int? highest, int? steps}) async {
    await store.set({'need': ?need, 'highest': ?highest, 'steps': ?steps});
    _rebuild();
    notifyListeners();
  }

  // ---- connection

  int? _trying;
  Future<void> _loop = Future.value();
  BandLink? _opening;

  /// The link of the band that is connected now.
  BandLink? connected;

  /// Connects to the saved band and keeps trying while the app is open.
  void start() {
    if (_closed || !hasBand || _band != null || _trying == _round) return;
    final round = _trying = ++_round, before = _loop;
    _loop = () async {
      await before; // two at once would break each other's connection
      await _keepConnected(round);
      if (_trying == round) _trying = null;
    }();
  }

  bool _over(int round) => _closed || round != _round;

  Future<void> _keepConnected(int round) async {
    while (!_over(round) && !_away && hasBand) {
      _set(LinkState.connecting);
      try {
        radioState = await radio.prepare();
      } catch (_) {
        radioState = RadioState.off;
      }
      if (_over(round)) return;
      if (radioState == RadioState.ready) {
        try {
          return await _adopt(radio.band(bandId!), round);
        } catch (e) {
          if (_over(round)) return;
          if (_code(e) != 'PROTOCOL') problem = null;
        }
      }
      _set(LinkState.waiting);
      await Future<void>.delayed(retry);
    }
  }

  static Future<void> _quiet(Future<void> Function() f) async {
    try {
      await f();
    } catch (_) {}
  }

  /// The Bluetooth library throws errors of its own kinds. All of them mean the same to a person: the link does not work.
  static String _code(Object e) => e is BandError ? e.code : 'LINK_FAILED';

  /// [newId] is set at the first connection: it is stored before the first download, which starts at the beginning of that band's log.
  /// While this runs the person may delete everything or choose another band. Then [round] is over, and nothing more is stored.
  Future<void> _adopt(BandLink l, int round, {String? newId}) async {
    final b = Band(l);
    void still() {
      if (_over(round) || !b.isOpen) throw const BandError('DISCONNECTED');
    }

    _opening = l;
    try {
      await b.connect().timeout(const Duration(seconds: 180));
      still();
      final i = await b.info();
      still();
      if (i.protocol > protocolVersion) {
        problem = 'This band has newer software than the app. Update the app.';
        notifyListeners();
        throw const BandError('PROTOCOL');
      }
      if (newId != null) {
        final all = {...?store.settings['nexts'] as Map?}, old = bandId;
        if (old != null) all[old] = store.settings['next'] ?? 0;
        await store.set({'band': newId, 'next': all[newId] ?? 0, 'nexts': all, 'fixes': const <Object?>[]});
        still();
      }
      outdated = i.protocol < protocolVersion;
      if (!outdated) await _clocks(b, i, still);
      still();
      await _events?.cancel();
      still();
      _events = b.events.listen(_onEvent);
      _band = b;
      connected = l;
      problem = null;
      _took(i);
      _set(LinkState.connected);
      if (!outdated) {
        await _quiet(_sendAlarm);
        if (_wantLive && _band == b) await _quiet(() => b.stream(StreamBit.vitals | StreamBit.ppg));
      }
    } catch (_) {
      if (_band != b) await _quiet(() => b.close().timeout(const Duration(seconds: 5)));
      rethrow;
    } finally {
      if (_opening == l) _opening = null;
    }
    if (_band != b) return;
    _every?.cancel();
    var n = 0;
    _every = Timer.periodic(const Duration(minutes: 1), (_) => ++n % 5 == 0 ? sync() : refresh());
    unawaited(outdated ? update.look() : sync());
  }

  // ---- the two clocks

  /// Set while phone and band disagree about the time. Nothing is downloaded until it is answered, so nothing gets a wrong date.
  ClockQuestion? clockQuestion;

  /// Compares the clocks and sets the band's. Up to ten minutes apart, the band simply gets the phone's time. A band that nobody has told the time since it
  /// started counts from its start: its minutes of this run are moved to where they belong. Further apart, one of the two is wrong and we do not guess:
  /// returns false and asks. With [sure] the person has said that the phone is right, and what the band wrote on the wrong clock moves along.
  Future<bool> _clocks(Band b, Info i, void Function() still, {bool sure = false}) async {
    final now = unixOf(clock()), told = i.time >= ClockFix.told, last = store.minutes.lastOrNull?.time, asked = clockQuestion != null;
    final other = told ? i.time : (last != null && last > now + Store.slack ? last : null);
    if (other != null && (other - now).abs() > Store.slack && !sure) {
      clockQuestion = ClockQuestion(phone: now, other: other, fromBand: told);
      alarmOnBand = false;
      notifyListeners();
      return false;
    }
    if (!told || (i.time - now).abs() > Store.slack) {
      final (_, end) = await b.logRange();
      still();
      // noted before the band's clock changes: from then on nobody can tell any more how far it was off
      await store.set({
        'fixes': [
          for (final f in [...store.fixes, ClockFix(end: end, band: i.time, shift: now - i.time)]) f.pack(),
        ],
      });
      still();
    }
    if (!told || (i.time - now).abs() > 2) await b.setTime(clock());
    still();
    await store.applyFixes();
    still();
    if (sure) {
      final n = await store.setAside(now + Store.slack);
      still();
      if (n > 0) await store.set({'undated': undated + n});
    }
    if (asked || sure) {
      clockQuestion = null;
      _rebuild();
      notifyListeners();
      if (_band == b) await _quiet(_sendAlarm);
    }
    return true;
  }

  /// The person has looked at the phone's date and time and says that they are right.
  Future<void> phoneIsRight() => sync(sure: true);

  /// Minutes that cannot be placed, and minutes that did not arrive. The person is told until they say that they have read it.
  int get undated => store.settings['undated'] as int? ?? 0;
  int get lost => store.settings['lost'] as int? ?? 0;
  Future<void> readLosses() async {
    final kept = store.set({'undated': 0, 'lost': 0});
    notifyListeners();
    await kept;
  }

  void _took(Info i) {
    info = i;
    if (i.batteryPct > 0 && i.batteryPct != store.settings['battery']) unawaited(store.set({'battery': i.batteryPct}));
    notifyListeners();
  }

  void _set(LinkState s) {
    link = s;
    notifyListeners();
  }

  void _onEvent(BandEvent e) {
    switch (e) {
      case VitalsEvent(:final vitals):
        live.value(vitals);
        if (info case final i? when i.batteryPct != vitals.batteryPct || i.flags != vitals.flags) {
          _took(
            Info(
              protocol: i.protocol,
              fwMajor: i.fwMajor,
              fwMinor: i.fwMinor,
              flags: vitals.flags,
              batteryPct: vitals.batteryPct,
              uptimeS: i.uptimeS,
              logCount: i.logCount,
              time: i.time,
            ),
          );
        }
      case PpgSample(:final counts):
        live.sample(counts);
      case EcgSamples(:final microvolts, :final missing):
        if (ecgStep == EcgStep.touch || ecgStep == EcgStep.check) _ecgBegins(); // the note that it runs got lost
        if (ecgStep == EcgStep.recording) {
          _ecgGap(missing);
          ecg.addAll(microvolts);
          _ecgShow();
          notifyListeners();
        }
      case EcgStateEvent(:final state, :final missing):
        _onEcg(state, missing);
      case OxygenEvent(:final reading):
        _onOxygen(reading);
      case AlarmEvent(:final payload):
        alarmRings = payload.isNotEmpty && payload[0] == 1;
        notifyListeners();
        // Set tomorrow's only once the buzzing has ended: a new alarm stops the one that rings.
        if (!alarmRings) unawaited(_quiet(_sendAlarm));
      case Disconnected():
        _gone();
      case VariabilityEvent() || MotionSample():
        break;
    }
  }

  void _gone() {
    final b = _band;
    _band = null;
    connected = null;
    info = null;
    alarmRings = false;
    _every?.cancel();
    _again?.cancel();
    live.clear();
    update.linkLost();
    if (ecgRuns) _ecgProblem('The band is out of reach', 'Keep it near your phone and start again.');
    if (oxygenStep == OxygenStep.measuring) _oxygenProblem('The band is out of reach', 'Keep it near your phone and start again.');
    if (_closed) return;
    _set(LinkState.waiting);
    final before = _loop;
    _loop = () async {
      await before;
      if (b != null) await _quiet(() => b.close().timeout(const Duration(seconds: 5)));
    }();
    if (!_away) start();
  }

  Future<void> _drop() async {
    _round++;
    update.reset();
    final b = _band, o = _opening;
    _band = null;
    connected = null;
    _every?.cancel();
    _again?.cancel();
    await _events?.cancel();
    _events = null;
    if (o != null) unawaited(_quiet(o.close)); // a connection that is still being made
    if (b != null) await _quiet(() => b.close().timeout(const Duration(seconds: 5)));
    info = null;
    outdated = false;
    clockQuestion = null;
    live.clear();
  }

  /// The app went to the background, or came back.
  void away(bool on) {
    if (_away == on) return;
    _away = on;
    if (on) {
      if (_band case final b?) unawaited(_quiet(() => b.stream(0)));
      const why = 'You left the app or the screen went dark, and that ends a reading. Nothing was saved. Stay in the app until it is done.';
      if (ecgRuns) {
        unawaited(stopEcg());
        _ecgProblem('The recording was ended', why);
      }
      if (oxygenStep == OxygenStep.measuring) {
        unawaited(stopOxygen());
        _oxygenProblem('The reading was ended', why);
      }
    } else if (_band == null) {
      start();
    } else {
      setLive(_wantLive);
      unawaited(sync());
    }
    notifyListeners(); // the date may have changed
  }

  bool get isAway => _away;

  Future<void> refresh() async {
    final b = _band;
    if (b == null) return;
    await _quiet(() async {
      final i = await b.info();
      if (_band == b) _took(i);
    });
  }

  // ---- first connection

  /// Called once the person has said that this is their band. Pairs, and keeps it as the band of this app.
  Future<void> pair(String id, BandLink l) async {
    await _drop();
    await _adopt(l, _round, newId: id);
  }

  /// Lets go of the band, also of one that is just being connected.
  Future<void> letGo() async {
    await _drop();
    await _quiet(() => _loop.timeout(const Duration(seconds: 5)));
  }

  // ---- download

  Timer? _again;

  Future<void> sync({bool sure = false}) async {
    final b = _band;
    if (b == null || syncing != null || outdated || reading || update.running) return;
    void still() {
      if (_closed || _band != b) throw const BandError('DISCONNECTED');
    }

    _again?.cancel();
    syncing = (0, 0);
    notifyListeners();
    var done = false;
    try {
      final i = await b.info();
      still();
      if (!await _clocks(b, i, still, sure: sure)) {
        done = true;
        return;
      }
      var next = store.settings['next'] as int? ?? 0;
      final (first, end) = await b.logRange();
      still();
      if (next > 0 && next < first) await store.set({'lost': lost + first - next, 'next': first}); // the band had no room left and wrote over them
      still();
      if (next > end || next < first) next = first; // also for another band or an erased log
      final from = next, total = end - from;
      while (next < end) {
        final got = await b.sync(
          since: next,
          count: 2880, // saved every two days, so a lost connection costs little
          onProgress: (n, _) {
            if (n % 48 == 0) {
              syncing = (next - from + n, total);
              notifyListeners();
            }
          },
        );
        still();
        final missing = b.missing.length, r = await store.add(got, now: unixOf(clock()));
        still();
        next = math.min(end, next + 2880);
        // one write: the place to go on from, and what the person has to know about the minutes before it
        await store.set({'next': next, if (r.undated > 0) 'undated': undated + r.undated, if (missing > 0) 'lost': lost + missing});
        still();
      }
      await store.set({'synced': unixOf(clock()), 'fixes': const <Object?>[]});
      _rebuild();
      done = true;
      if (alarmOn && !alarmOnBand) await _quiet(_sendAlarm);
      if (update.offer == UpdateOffer.unknown) unawaited(update.look());
    } catch (_) {
      if (!_closed) _rebuild(); // what did arrive is kept; the next round goes on from there
    } finally {
      syncing = null;
      notifyListeners();
      if (!done && !_closed && _band == b) _again = Timer(retry * 5, sync);
    }
  }

  // ---- alarm, finding, live

  /// The next time the alarm should ring.
  DateTime get nextAlarm {
    final n = clock(), t = DateTime(n.year, n.month, n.day, alarmMinute ~/ 60, alarmMinute % 60);
    return t.isAfter(n.add(const Duration(seconds: 5))) ? t : DateTime(n.year, n.month, n.day + 1, alarmMinute ~/ 60, alarmMinute % 60);
  }

  /// true when the band itself holds the alarm, so it rings without the phone
  bool alarmOnBand = false;
  bool alarmRings = false;

  /// Stops the buzzing. The band answers with an event, and then tomorrow's alarm is set.
  Future<void> stopAlarm() async {
    if (_band case final b?) await _quiet(() => b.setAlarm(null));
  }

  Future<void> setAlarm({bool? on, int? minute}) async {
    await store.set({'alarmOn': on ?? alarmOn, 'alarm': minute ?? alarmMinute});
    alarmOnBand = false;
    notifyListeners();
    await _quiet(_sendAlarm);
  }

  Future<void> _sendAlarm() async {
    alarmOnBand = false;
    final b = _band;
    if (b == null || outdated || clockQuestion != null) return;
    await b.setAlarm(alarmOn ? nextAlarm : null);
    if (_band != b) return;
    alarmOnBand = alarmOn;
    notifyListeners();
  }

  /// Buzzes three times and runs a light down the bar. Reports which light is on.
  Future<void> find(void Function(int light) onStep) async {
    final b = _band;
    if (b == null) return;
    for (var k = 0; k < 12; k++) {
      onStep(k % 4);
      final wait = Future<void>.delayed(const Duration(milliseconds: 225));
      await _quiet(() => b.light([for (var i = 0; i < 4; i++) i == k % 4 ? 255 : 0], ms: 400));
      if (k % 4 == 0) await _quiet(() => b.haptic(14));
      await wait;
    }
  }

  void setLive(bool on) {
    _wantLive = on;
    if (_band case final b?) unawaited(_quiet(() => b.stream(on && !_away ? StreamBit.vitals | StreamBit.ppg : 0)));
    if (!on) live.clear();
  }

  // ---- blood oxygen: an estimate, never calibrated against a reference

  OxygenStep oxygenStep = OxygenStep.ready;
  int oxygenProgress = 0;
  String oxygenTitle = '', oxygenText = '';

  /// the last good reading: per cent, and when
  int? get oxygen => store.settings['oxygen'] as int?;
  DateTime? get oxygenAt => store.settings['oxygenAt'] is int ? at(store.settings['oxygenAt']! as int) : null;

  Timer? _oxygenOver;

  void _oxygenProblem(String title, String text) {
    _oxygenOver?.cancel();
    oxygenTitle = title;
    oxygenText = text;
    oxygenStep = OxygenStep.problem;
    notifyListeners();
  }

  void _oxygenCharging() => _oxygenProblem('Take the band off charge', 'It turns its lights off while it charges. Put it on your wrist, then start again.');

  int _oxygenRound = 0;

  Future<void> startOxygen() async {
    final b = _band;
    if (b == null) return _oxygenProblem('The band is out of reach', 'Keep it near your phone and start again.');
    if (_notNow case (final title, final text)?) return _oxygenProblem(title, text);
    if (oxygenStep == OxygenStep.measuring) return;
    final round = ++_oxygenRound;
    oxygenStep = OxygenStep.measuring;
    oxygenProgress = 0;
    _oxygenOver?.cancel();
    _oxygenOver = Timer(oxygenLimit, () {
      if (oxygenStep != OxygenStep.measuring) return;
      unawaited(stopOxygen());
      _oxygenProblem('The band stopped answering', 'Nothing was measured. Keep the band near your phone and start again.');
    });
    notifyListeners();
    try {
      await b.startSpo2();
    } catch (e) {
      if (round != _oxygenRound || oxygenStep != OxygenStep.measuring) return; // stopped, or already told why
      switch (_code(e)) {
        case 'REFUSED_CHARGING':
          _oxygenCharging();
        case 'NO_SENSOR':
          _oxygenProblem("This band can't measure it", 'Its sensor has no red and infrared light, or does not answer.');
        case 'DISCONNECTED' || 'LINK_FAILED':
          _oxygenProblem('The band is out of reach', 'Keep it near your phone and start again.');
        default:
          _oxygenProblem("That didn't start", 'Wait a few seconds and start again.');
      }
    }
  }

  /// Why no reading can start now: title and text, or null.
  (String, String)? get _notNow => outdated
      ? ('Update the band first', 'This band has older software than the app. Open Band and tap Update.')
      : update.running
      ? ('The band is being updated', 'Wait until that is done, then start again.')
      : null;

  Future<void> stopOxygen() async {
    if (oxygenStep != OxygenStep.measuring) return;
    _oxygenOver?.cancel();
    oxygenStep = OxygenStep.ready;
    notifyListeners();
    if (_band case final b?) await _quiet(b.stopSpo2);
  }

  void _onOxygen(Spo2Event e) {
    if (oxygenStep != OxygenStep.measuring) return;
    switch (e.state) {
      case Spo2State.measuring:
        oxygenProgress = e.progressPct;
        notifyListeners();
      case Spo2State.done:
        _oxygenOver?.cancel();
        oxygenStep = OxygenStep.done;
        unawaited(store.set({'oxygen': (e.spo2X10 / 10).round(), 'oxygenAt': unixOf(clock())}));
        notifyListeners();
      case Spo2State.moved:
        _oxygenProblem('Your arm moved', 'Rest it on a table and keep your hand loose for 35 seconds.');
      case Spo2State.charger:
        _oxygenCharging();
      default:
        _oxygenProblem("The signal isn't clear", 'Move the band a finger above your wrist bone, a little tighter, and warm your hand. Then try again.');
    }
  }

  // ---- ECG

  static const int ecgSeconds = 30;
  EcgStep ecgStep = EcgStep.ready;
  List<int?> ecg = []; // as the band sends it; null: lost on the way
  List<int?> ecgShown = []; // the same without mains hum and the right way up
  EcgRecording? ecgSaved;
  String ecgTitle = '', ecgText = '';
  int _ecgRound = 0, _ecgSent = 0; // the reading on the screen, and the last one the band was asked to start

  /// The wrist that wears the band; null until it was asked.
  Wrist? get wrist => Wrist.values.asNameMap()[store.settings['wrist']];
  Future<void> setWrist(Wrist w) async {
    final kept = store.set({'wrist': w.name});
    notifyListeners();
    await kept;
  }

  /// Notes the other wrist for one saved recording. The setting for the next one stays.
  Future<void> setEcgWrist(EcgRecording r, Wrist w) async {
    final kept = store.setEcgWrist(r, w), n = store.ecgs.firstWhere((x) => x.time == r.time, orElse: () => r);
    if (ecgSaved?.time == r.time) {
      ecgSaved = n;
      if (ecgStep == EcgStep.done) ecgShown = n.shown;
    }
    notifyListeners();
    await kept;
  }

  /// Cleans the last six seconds again with every block; what is older stays as it was drawn.
  void _ecgShow() {
    final from = math.max(0, ecg.length - 1500);
    ecgShown = [...ecgShown.take(from), ...upright(withoutHum(ecg.sublist(from)), wrist)];
  }

  void _ecgSet(EcgStep s) {
    ecgStep = s;
    notifyListeners();
  }

  Timer? _ecgOver;

  void _ecgBegins() {
    ecg = [];
    ecgShown = [];
    _ecgSet(EcgStep.recording);
  }

  /// Keeps the place of samples that never arrived. Two sides of a gap that touch would look like a heartbeat that was not there.
  void _ecgGap(int samples) => ecg.addAll(List.filled(math.min(samples, math.max(0, ecgSeconds * 250 - ecg.length)), null));

  void _ecgProblem(String title, String text) {
    _ecgOver?.cancel();
    ecgTitle = title;
    ecgText = text;
    _ecgSet(EcgStep.problem);
  }

  /// [handsOff] is the time to take the hand off the metal before the band checks it.
  Future<void> startEcg({Duration handsOff = const Duration(milliseconds: 2500)}) async {
    final round = ++_ecgRound, b = _band;
    if (b == null) return _ecgProblem('The band is out of reach', 'Keep it near your phone and start again.');
    if (_notNow case (final title, final text)?) return _ecgProblem(title, text);
    if (charging) return _ecgSet(EcgStep.charging);
    ecg = [];
    ecgShown = [];
    _ecgSet(EcgStep.check);
    await Future<void>.delayed(handsOff);
    // a download shares the numbers that show what got lost, and it would take room from the recording
    for (var i = 0; i < 80 && syncing != null && round == _ecgRound; i++) {
      await Future<void>.delayed(const Duration(milliseconds: 100));
    }
    if (round != _ecgRound || ecgStep != EcgStep.check) return;
    if (syncing != null) return _ecgProblem('Your days are still coming in', 'Start again when the band has sent them all. The Band page shows how far it is.');
    _ecgOver?.cancel();
    _ecgOver = Timer(ecgLimit, () {
      if (!ecgRuns || round != _ecgRound) return;
      final all = ecg.length >= ecgSeconds * 250 - 250; // only the last word of the band is missing
      if (all) return _ecgSave();
      unawaited(stopEcg());
      _ecgProblem('The band stopped answering', 'Nothing was saved. Keep the band near your phone and start again.');
    });
    try {
      await _quiet(() => b.stream(0)); // nothing else may go out during a recording, or a gap could not be measured
      if (round != _ecgRound) return;
      _ecgSent = round;
      await b.startEcg(ecgSeconds);
      if (round != _ecgRound) {
        if (_ecgSent == round) await _quiet(b.stopEcg); // else it would stop the reading after this one
        return;
      }
      if (ecgStep == EcgStep.check) _ecgSet(EcgStep.touch);
    } catch (e) {
      if (round != _ecgRound || !ecgRuns) return;
      switch (_code(e)) {
        case 'REFUSED_CHARGING':
          _ecgOver?.cancel();
          _ecgSet(EcgStep.charging);
        case 'FRAME_ON_SKIN':
          _ecgProblem('The metal is touching skin', 'Move the band so the metal pad in its side is clear of your wrist, take your hand off, and start again.');
        case 'NO_SENSOR':
          _ecgProblem("The ECG part doesn't answer", 'Take the band off your wrist, charge it for a minute without touching its metal, then start again.');
        case 'DISCONNECTED' || 'LINK_FAILED':
          _ecgProblem('The band is out of reach', 'Keep it near your phone and start again.');
        default:
          _ecgProblem("That didn't start", 'Wait a few seconds and start again.');
      }
    }
  }

  Future<void> stopEcg() async {
    _ecgRound++;
    _ecgOver?.cancel();
    _ecgSet(EcgStep.ready);
    if (_band case final b?) await _quiet(b.stopEcg);
  }

  void _ecgSave() {
    _ecgOver?.cancel();
    final now = unixOf(clock()), time = now - ecg.length ~/ 250;
    final r = EcgRecording(
      time: time,
      zone: phoneZone(time),
      bpm: ecgRate(withoutHum(ecg)),
      microvolts: List.unmodifiable(ecg),
      simulated: simulated,
      wrist: wrist,
    );
    ecgShown = r.shown;
    ecgSaved = r;
    unawaited(_quiet(() => store.addEcg(r)));
    _ecgSet(EcgStep.done);
  }

  void _onEcg(int state, int missing) {
    if (!ecgRuns) return;
    switch (state) {
      case EcgState.recording:
        _ecgBegins();
      case EcgState.finished:
        _ecgGap(missing);
        _ecgSave();
      case EcgState.fingerLifted:
        _ecgProblem('Your finger came off', 'Nothing was saved. Rest your finger on the metal pad and leave it there for 30 seconds.');
      case EcgState.noFinger:
        _ecgProblem(
          'No finger on the metal pad',
          'The band waited ten seconds. Start again and rest one finger on the metal pad in its side. If it still finds no finger, charge the band off your wrist for a minute first.',
        );
      case EcgState.charger:
        _ecgOver?.cancel();
        _ecgSet(EcgStep.charging);
    }
  }

  // ---- data

  /// Raw signals from the last hour. A band that has none throws a [BandError].
  Future<List<RawSignals>> lastHour() async {
    final b = _band;
    if (b == null) throw const BandError('DISCONNECTED');
    if (update.running || reading) throw const BandError('BUSY');
    final i = await b.rawInfo(), from = unixOf(clock()) - 3600, pages = <RawSignals>[];
    // one page holds about 16 seconds
    await b.rawSync(since: math.max(i.first, i.next - 260), onPage: (p) => p.time >= from ? pages.add(p) : null);
    return pages;
  }

  Future<void> deleteEcg(EcgRecording r) async {
    await store.deleteEcg(r);
    if (ecgSaved?.time == r.time) {
      ecgSaved = null;
      if (ecgStep == EcgStep.done) ecgStep = EcgStep.ready;
    }
    notifyListeners();
  }

  Future<void> eraseBand() async {
    final b = _band;
    if (b == null) throw const BandError('DISCONNECTED');
    if (update.running || reading) throw const BandError('BUSY');
    await b.eraseLog();
    await _quiet(b.rawErase);
    if (_band != b) return;
    await store.set({'next': 0, 'fixes': const <Object?>[]});
  }

  Future<void> deleteEverything() async {
    update.reset();
    await _quiet(clearExports);
    if (_band case final b?) await _quiet(() => b.setAlarm(null).timeout(const Duration(seconds: 2)));
    await _drop();
    await store.deleteAll();
    link = LinkState.none;
    ecgSaved = null;
    ecgStep = EcgStep.ready;
    oxygenStep = OxygenStep.ready;
    problem = null;
    _rebuild();
    notifyListeners();
  }

  /// Lets go of the band and waits until everything is written. Call it before the folder goes away.
  Future<void> shut() async {
    _closed = true;
    _ecgOver?.cancel();
    _oxygenOver?.cancel();
    await _drop();
    while (syncing != null) {
      await Future<void>.delayed(const Duration(milliseconds: 10));
    }
    await store.idle;
  }

  @override
  void dispose() {
    _closed = true;
    _ecgOver?.cancel();
    _oxygenOver?.cancel();
    if (_awake) awake(_awake = false);
    unawaited(_drop());
    update.dispose();
    live.dispose();
    super.dispose();
  }
}

class AppScope extends InheritedNotifier<AppModel> {
  const AppScope({super.key, required AppModel model, required super.child}) : super(notifier: model);
  static AppModel of(BuildContext c) => c.dependOnInheritedWidgetOfExactType<AppScope>()!.notifier!;
  static AppModel read(BuildContext c) => c.getInheritedWidgetOfExactType<AppScope>()!.notifier!;
}
