import 'dart:convert';
import 'dart:io';
import 'dart:math' as math;
import 'dart:typed_data';

import 'package:flutter_test/flutter_test.dart';
import 'package:loop0/loop0.dart';
import 'package:loop0_app/model/alarms.dart';
import 'package:loop0_app/model/app_model.dart';
import 'package:loop0_app/model/demo_radio.dart';
import 'package:loop0_app/model/exports.dart';
import 'package:loop0_app/model/history.dart';
import 'package:loop0_app/model/radio.dart';
import 'package:loop0_app/model/store.dart';
import 'package:loop0_app/screens/ready.dart';
import 'package:loop0_app/words.dart';

import 'fake_band.dart';

final _began = DateTime.now();

/// Always the same evening, and it goes on from there: the night is over whatever the time is where the tests run.
DateTime evening() => DateTime(2026, 12, 23, 18, 40).add(DateTime.now().difference(_began));

/// The real firmware core on this computer: firmware/tests, make sim.
class FirmwareRadio implements BandRadio {
  FirmwareRadio({this.speed = 20, this.charging = false, this.onSkin = false, this.days = 3, this.measured = false});
  int speed, days;
  bool charging, onSkin;

  /// the last night comes from motion and pulse through the band's own code
  bool measured;
  final List<Process> running = [];
  @override
  Future<RadioState> prepare() async => RadioState.ready;
  @override
  Stream<FoundBand> search() => Stream.value(const FoundBand('sim', -40));
  @override
  BandLink band(String id) => _FirmwareLink(this);
}

class _FirmwareLink implements BandLink {
  _FirmwareLink(this.radio);
  final FirmwareRadio radio;
  late Process _p;
  @override
  UpdateLink? get update => null;
  @override
  Future<void> link() async {}
  @override
  Future<void> open(void Function(Uint8List) onFrame, void Function() onClose) async {
    _p = await Process.start('../../firmware/tests/band_sim', [
      '${radio.speed}',
      radio.charging ? '1' : '0',
      radio.onSkin ? '1' : '0',
      '${unixOf(evening())}',
      '${radio.days}',
      '${evening().timeZoneOffset.inMinutes}',
    ], environment: radio.measured ? {'LOOP0_NIGHT': '1'} : null);
    radio.running.add(_p);
    _p.stdin.done.ignore(); // writing to a band that has just been killed: the end of its output says that it is gone
    var b = Uint8List(0);
    _p.stdout.listen((d) {
      b = Uint8List.fromList([...b, ...d]);
      while (b.length >= 2 && b.length >= 2 + (b[0] | b[1] << 8)) {
        final n = b[0] | b[1] << 8;
        onFrame(Uint8List.fromList(b.sublist(2, 2 + n)));
        b = b.sublist(2 + n);
      }
    }, onDone: onClose);
  }

  @override
  Future<void> send(Uint8List f) async => _p.stdin.add([f.length & 255, f.length >> 8, ...f]);
  @override
  Future<void> close() async => _p.kill(ProcessSignal.sigkill);
}

Future<void> until(bool Function() ok, [int seconds = 60]) async {
  final w = Stopwatch()..start();
  while (!ok()) {
    if (w.elapsed.inSeconds > seconds) fail('waited $seconds s');
    await Future<void>.delayed(const Duration(milliseconds: 20));
  }
}

void main() {
  late Directory home;
  setUp(() => home = Directory.systemTemp.createTempSync('loop0_test'));
  tearDown(() => home.existsSync() ? home.deleteSync(recursive: true) : null);

  Future<AppModel> model(BandRadio r, {DateTime Function()? clock, String folder = 'a'}) async {
    final s = Store(Directory('${home.path}/$folder'));
    await s.load();
    final m = AppModel(radio: r, store: s, clock: clock ?? evening, retry: const Duration(milliseconds: 100));
    addTearDown(() async {
      await m.shut();
      m.dispose();
    });
    return m;
  }

  test('the made-up band goes on with the same log after the app was closed: tomorrow has data', () async {
    final day0 = evening(), folder = Directory('${home.path}/demo');
    Future<int> run(DateTime now) async {
      final s = Store(folder);
      await s.load();
      final m = AppModel(
        radio: await DemoRadio.of(s, clock: () => now),
        store: s,
        clock: () => now,
        demo: true,
      )..start();
      final until = DateTime.now().add(const Duration(seconds: 20));
      while (m.store.settings['synced'] != now.millisecondsSinceEpoch ~/ 1000 && DateTime.now().isBefore(until)) {
        await Future<void>.delayed(const Duration(milliseconds: 10));
      }
      final last = s.minutes.last.time;
      await m.shut();
      m.dispose();
      return last;
    }

    final first = await run(day0), second = await run(day0.add(const Duration(days: 1)));
    expect(second - first, 86400);
  });

  group('with the real firmware core', () {
    test('pairs, downloads, and goes on where it stopped', () async {
      final r = FirmwareRadio(), m = await model(r);
      await m.pair('sim', r.band('sim'));
      expect((m.link, m.battery, m.hasBand, m.simulated), (LinkState.connected, 82, true, true));
      await until(() => m.syncing == null && m.syncedAt != null);
      expect(m.store.minutes.length, 3 * 1440);
      expect(m.store.settings['next'], 3 * 1440);
      final d = m.today;
      expect(d.night, isNotNull);
      expect(d.night!.night.asleep, inInclusiveRange(380, 520));
      expect(d.sleep, greaterThan(70));

      // the same phone later: everything is still there and nothing comes twice
      final again = await model(FirmwareRadio());
      expect(again.store.minutes.length, 3 * 1440);
      again.start();
      await until(() => again.link == LinkState.connected && again.syncing == null);
      expect(again.store.minutes.map((x) => x.time).toSet().length, again.store.minutes.length);
    });

    test('sleep stages, from motion and pulse on the band to the Sleep screen', () async {
      final r = FirmwareRadio(days: 2, measured: true), m = await model(r);
      await m.pair('sim', r.band('sim'));
      await until(() => m.syncing == null && m.syncedAt != null);
      final v = m.today.night!, s = v.stage!, half = s.length ~/ 2;
      int count(Iterable<Stage> x, Stage k) => x.where((y) => y == k).length;
      expect(s.length, v.night.inBed);
      expect(s.length - v.stageMinutes(Stage.awake), closeTo(v.night.asleep, 1));
      // made up: in bed at 23:00, asleep 12 minutes later, deep early, REM late, up once from 2:20
      final bed = DateTime(2026, 12, 22, 23);
      expect(
        DateTime.fromMillisecondsSinceEpoch(v.night.start * 1000).difference(bed).inMinutes,
        inInclusiveRange(10, 25),
        reason: 'the last still seconds before sleep may count',
      );
      expect(count(s.take(half), Stage.deep), greaterThan(count(s.skip(half), Stage.deep) + 30));
      expect(count(s.skip(half), Stage.rem), greaterThan(count(s.take(half), Stage.rem) + 15));
      expect(count(s.skip(175).take(25), Stage.awake), greaterThan(4));
    });

    test('comes back by itself when the band was gone', () async {
      final r = FirmwareRadio(days: 1), m = await model(r);
      await m.pair('sim', r.band('sim'));
      await until(() => m.syncing == null && m.syncedAt != null);
      final seen = <(LinkState, int?)>[];
      m.addListener(() => seen.add((m.link, m.battery)));
      r.running.last.kill(ProcessSignal.sigkill);
      await until(() => r.running.length == 2 && m.link == LinkState.connected);
      expect(seen, contains((LinkState.waiting, 82)), reason: 'it says so, and keeps the last battery level');
    });

    test('live pulse, finding, alarm', () async {
      final r = FirmwareRadio(days: 1), m = await model(r);
      await m.pair('sim', r.band('sim'));
      await m.setAlarms(const [Alarm(405)]);
      expect(m.alarmOnBand, isTrue);
      m.setLive(true);
      await until(() => (m.live.vitals?.confidence ?? 0) > 60 && m.live.wave.length == Live.length);
      expect(m.live.vitals!.hrX10 / 10, closeTo(62, 6));
      m.setLive(false);
      expect(m.live.wave, isEmpty);
      final lights = <int>[];
      await m.find(lights.add);
      expect(lights, [0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3]);
    });

    test('the alarm rings, stops when told to, and is set for tomorrow', () async {
      final began = DateTime.now(), at0 = DateTime(2026, 12, 23, 18, 40);
      DateTime fast() => at0.add(DateTime.now().difference(began) * 20); // the simulated band runs 20 times faster than real time
      final r = FirmwareRadio(days: 1), m = await model(r, clock: fast);
      await m.pair('sim', r.band('sim'));
      await until(() => m.syncing == null);
      final t = fast().add(const Duration(minutes: 2));
      await m.setAlarms([Alarm(t.hour * 60 + t.minute)]);
      expect((m.alarmOnBand, m.alarmRings), (true, false));
      await until(() => m.alarmRings);
      await m.stopAlarm();
      await until(() => !m.alarmRings && m.alarmOnBand);
      expect(m.nextAlarm!.day, 24);
      await Future<void>.delayed(const Duration(seconds: 1));
      expect(m.alarmRings, isFalse, reason: 'it does not start again');
    });

    test('ECG: 30 seconds, saved, and shared as a page', () async {
      final r = FirmwareRadio(days: 1), m = await model(r);
      await m.pair('sim', r.band('sim'));
      await until(() => m.syncing == null);
      final seen = <EcgStep>{};
      m.addListener(() => seen.add(m.ecgStep));
      await m.setWrist(Wrist.left);
      await m.startEcg(handsOff: Duration.zero);
      await until(() => m.ecgStep == EcgStep.done);
      expect(seen, containsAll([EcgStep.check, EcgStep.touch, EcgStep.recording, EcgStep.done]));
      final e = m.ecgSaved!;
      expect(e.seconds, closeTo(30, 1));
      expect(e.bpm, closeTo(62, 3));
      await m.store.idle; // written
      expect((await model(r)).store.ecgs.single.microvolts, e.microvolts);
      final pdf = ecgPdf(e);
      if (Platform.environment['LOOP0_PICTURES'] case final d?) File('$d/ecg.pdf').writeAsBytesSync(pdf);
      final raw = await m.lastHour(), csv = rawCsv(raw);
      expect(csv['ecg.csv']!.split('\n').length, greaterThan(7000));
      expect(csv['light.csv'], contains('unix_s,light_counts'));
    });

    test('blood oxygen: measured, kept, and its raw light can be exported', () async {
      final r = FirmwareRadio(days: 1), m = await model(r);
      await m.pair('sim', r.band('sim'));
      await until(() => m.syncing == null);
      expect(m.oxygen, isNull);
      await m.startOxygen();
      expect(m.oxygenStep, OxygenStep.measuring);
      await until(() => m.oxygenStep != OxygenStep.measuring);
      expect((m.oxygenStep, m.oxygenTitle), (OxygenStep.done, ''));
      expect(m.oxygen, closeTo(97, 2));
      await m.store.idle; // written: nobody can restart a phone within the few milliseconds that takes
      expect((await model(r)).oxygen, m.oxygen, reason: 'it is still there after a restart');
      expect(rawCsv(await m.lastHour())['red_infrared.csv']!.split('\n').length, greaterThan(700));
      await m.startOxygen();
      await m.stopOxygen();
      await m.startOxygen();
      expect(m.oxygenStep, OxygenStep.measuring, reason: 'the band has really stopped, so it starts again');
    });

    test('blood oxygen is refused on the charger, and ends when the band goes away', () async {
      final a = FirmwareRadio(days: 1, charging: true), m = await model(a);
      await m.pair('sim', a.band('sim'));
      await m.startOxygen();
      expect((m.oxygenStep, m.oxygenTitle, m.oxygen), (OxygenStep.problem, 'Take the band off charge', null));
      final b = FirmwareRadio(days: 1), n = await model(b, folder: 'b');
      await n.pair('sim', b.band('sim'));
      await n.startOxygen();
      b.running.last.kill(ProcessSignal.sigkill);
      await until(() => n.oxygenStep == OxygenStep.problem);
      expect(n.oxygenTitle, 'The band is out of reach');
    });

    test('ECG is refused on the charger and with the metal on skin', () async {
      final a = FirmwareRadio(days: 1, charging: true), m = await model(a);
      await m.pair('sim', a.band('sim'));
      expect(m.charging, isTrue);
      await m.startEcg(handsOff: Duration.zero);
      expect(m.ecgStep, EcgStep.charging);
      final b = FirmwareRadio(days: 1, onSkin: true), n = await model(b, folder: 'b');
      await n.pair('sim', b.band('sim'));
      await n.startEcg(handsOff: Duration.zero);
      expect((n.ecgStep, n.ecgTitle), (EcgStep.problem, 'The metal is touching skin'));
    });

    test('right wrist: the band sends the trace upside down, the app shows it upright', () async {
      final r = DemoRadio(days: 1, speed: 40), m = await model(r);
      r.rightWrist = () => m.wrist == Wrist.right;
      await m.pair('demo', r.band('demo'));
      int highest(List<int?> v) => v.nonNulls.reduce(math.max);
      int lowest(List<int?> v) => v.nonNulls.reduce(math.min);
      for (final w in Wrist.values) {
        await m.setWrist(w);
        await m.startEcg(handsOff: Duration.zero);
        await until(() => m.ecgStep == EcgStep.recording && m.ecgShown.length > 1000);
        expect(highest(m.ecgShown), greaterThan(-lowest(m.ecgShown) * 2), reason: 'live, $w');
        await until(() => m.ecgStep == EcgStep.done);
        await m.store.idle; // written
        final e = m.ecgSaved!, kept = (await model(r)).store.ecgs.first;
        expect(e.wrist, w);
        expect(e.bpm, closeTo(62, 3));
        expect(highest(e.shown), greaterThan(-lowest(e.shown) * 2), reason: 'saved, $w');
        expect(highest(e.microvolts) > -lowest(e.microvolts), w == Wrist.left, reason: 'the file holds what the band sent');
        expect((kept.time, kept.wrist), (e.time, w));
        expect(kept.microvolts, e.microvolts);
        expect(ecgCsv(e).split('\n')[1], endsWith(',${w.name}'));
        expect(latin1.decode(ecgPdf(e)), contains('Band on the ${w.name} wrist'));
      }
      expect((await model(r)).wrist, Wrist.right, reason: 'the choice stays');
      // chosen wrongly: put right afterwards, for this recording only
      final e = m.ecgSaved!, raw = e.microvolts;
      await m.setEcgWrist(e, Wrist.left);
      expect(m.ecgSaved!.wrist, Wrist.left);
      expect(m.ecgShown, m.ecgSaved!.shown);
      expect(m.ecgSaved!.shown, [for (final v in e.shown) -v!]);
      expect(m.wrist, Wrist.right);
      final again = (await model(r)).store.ecgs;
      expect((again.length, again.first.wrist), (2, Wrist.left));
      expect(again.first.microvolts, raw);
    });

    test('a recording from before the wrist setting still opens, and says that the wrist is not known', () async {
      final r = DemoRadio(days: 1), m = await model(r);
      await m.store.addEcg(EcgRecording(time: 1766000000, bpm: null, microvolts: [for (var i = 0; i < 600; i++) i], simulated: true));
      final f = m.store.folder.listSync(recursive: true).whereType<File>().firstWhere((f) => f.path.endsWith('1766000000.json'));
      expect(jsonDecode(f.readAsStringSync()), isNot(contains('wrist')));
      final e = (await model(r)).store.ecgs.single;
      expect(e.wrist, isNull);
      expect(e.shown, e.clean.microvolts);
      expect(latin1.decode(ecgPdf(e)), contains('may be upside down'));
    });

    test('mains hum is taken out of what is shown and counted, and stays in the saved signal', () async {
      final r = DemoRadio(days: 1, speed: 40, hum: 300), m = await model(r);
      await m.pair('demo', r.band('demo'));
      await m.startEcg(handsOff: Duration.zero);
      await until(() => m.ecgStep == EcgStep.done);
      double rough(List<int?> v) => [for (var i = 1; i < v.length - 1; i++) (v[i + 1]! - 2 * v[i]! + v[i - 1]!).abs()].reduce((a, b) => a + b) / v.length;
      await m.store.idle; // written
      final e = m.ecgSaved!, kept = (await model(r)).store.ecgs.single;
      expect(e.clean.mainsHz, 50);
      expect(e.clean.humUv, closeTo(300, 30));
      expect(e.bpm, closeTo(62, 3));
      expect(rough(m.ecgShown), lessThan(rough(e.microvolts) / 4));
      expect(kept.microvolts, e.microvolts, reason: 'the file holds what the band sent');
      final csv = ecgCsv(e).split('\n');
      expect(csv.first, 'seconds,microvolts,microvolts_without_hum,wrist');
      expect(csv[1001], '4.000,${e.microvolts[1000]},${e.clean.microvolts[1000]},');
      expect(latin1.decode(ecgPdf(e)), contains('50 Hz mains hum of about'));
    });

    test('no finger found: says to charge the band off the wrist, where it learns what untouched looks like', () async {
      final r = DemoRadio(days: 1, finger: false, speed: 40), m = await model(r);
      await m.pair('demo', r.band('demo'));
      await m.startEcg(handsOff: Duration.zero);
      await until(() => m.ecgStep == EcgStep.problem);
      expect(m.ecgTitle, 'No finger on the metal pad');
      expect(m.ecgText, contains('off your wrist'));
      expect(m.store.ecgs, isEmpty);
    });

    test('erases the band, keeps the phone; then erases the phone', () async {
      final r = FirmwareRadio(days: 1), m = await model(r);
      await m.pair('sim', r.band('sim'));
      await until(() => m.syncing == null && m.syncedAt != null);
      expect(await m.eraseBand(), isNull);
      await m.sync();
      expect(m.store.minutes.length, 1440);
      final export = Directory('${home.path}/export')..createSync();
      File('${export.path}/LOOP0-minutes.csv').writeAsStringSync('health data');
      exportFolder = () async => export;
      await m.deleteEverything();
      expect(export.existsSync(), isFalse, reason: 'an exported file is health data too');
      expect((m.hasBand, m.store.minutes.length, m.link), (false, 0, LinkState.none));
      expect((await model(r)).store.minutes, isEmpty);
    });
  });

  test('says empty only when minutes and raw signals are both gone', () async {
    final b = FakeBand(unixOf(DateTime(2026, 12, 26, 12)))
      ..off = 0
      ..live(3);
    final m = await model(b, clock: () => at(b.now));
    await m.pair('x', b.band('x'));
    await until(() => m.syncing == null && m.syncedAt != null);
    expect(eraseWords(await m.eraseBand()), 'The band is empty.');
    // the memory for raw signals can't, for one of the reasons there are; the minutes are gone all the same and get loaded from the start again
    for (final (status, code, words) in [(Status.busy, 'BUSY', 'the band is busy'), (Status.noSensor, 'NO_SENSOR', 'may still be there')]) {
      b.refuses[Cmd.rawErase] = status;
      await m.store.set({'next': 3});
      final said = await m.eraseBand();
      expect(said, code);
      expect(eraseWords(said), allOf(contains(words), isNot(contains('empty'))));
      expect(m.store.settings['next'], 0);
    }
    // the link breaks between the two
    b.refuses.clear();
    b.onCommand = (k) => k == Cmd.rawErase ? throw StateError('gone') : null;
    expect(eraseWords(await m.eraseBand()), contains('not certain'));
    // nothing at all was deleted: an error, as before
    b.onCommand = null;
    b.refuses[Cmd.logErase] = Status.busy;
    await m.store.set({'next': 3});
    await expectLater(m.eraseBand(), throwsA(isA<BandError>().having((e) => e.code, 'code', 'BUSY')));
    expect(m.store.settings['next'], 3);
  });

  group('the made-up band', () {
    test('has scores for a week, and tells that it is made up', () async {
      final r = DemoRadio(clock: () => DateTime(2026, 12, 23, 18, 40)), m = await model(r, clock: () => DateTime(2026, 12, 23, 18, 40));
      await m.pair('demo', r.band('demo'));
      await until(() => m.syncing == null && m.syncedAt != null);
      for (var i = 0; i < 7; i++) {
        final d = m.history.dayView(addDays(m.today.day, -i));
        expect(d.readyScore?.score, inInclusiveRange(20, 99), reason: '$i');
        expect(d.simulated, isTrue);
      }
      expect(m.today.before.length, 14);
    });
    test('has no raw signals and says so', () async {
      final r = DemoRadio(days: 1), m = await model(r);
      await m.pair('demo', r.band('demo'));
      expect(m.lastHour(), throwsA(isA<BandError>()));
    });
  });

  group('storage', () {
    LogRecord rec(int i, int time) => LogRecord(index: i, time: time, hrX10: 600, rmssdMs: 40, tempC100: 3300, steps: 0, confidence: 90, flags: 2);
    test('drops old, senseless and repeated times', () async {
      final s = Store(Directory('${home.path}/s'));
      await s.load();
      const t = 1766000000;
      final a = await s.add([rec(0, 60), rec(1, t), rec(2, t + 60), rec(3, t + 60), rec(4, t + 9999999)], now: t + 100);
      expect(a.kept, 2);
      expect(a.undated, 3, reason: 'nothing is dropped without being counted');
      expect(await s.add([rec(1, t), rec(2, t + 60), rec(5, t + 120)], now: t + 200), (kept: 1, undated: 0));
      expect((await s.allMinutes()).map((r) => r.time), [t, t + 60, t + 120]);
    });
    test('survives a write that was cut off and a damaged settings file', () async {
      final d = Directory('${home.path}/s'), s = Store(d);
      await s.load();
      await s.add([rec(0, 1766000000), rec(1, 1766000060)], now: 1766000100);
      await s.set({'band': 'x'});
      File('${d.path}/minutes.bin').writeAsBytesSync([1, 2, 3], mode: FileMode.append);
      File('${d.path}/settings.json').writeAsStringSync('{"ba');
      final t = Store(d);
      await t.load();
      expect((t.minutes.length, t.settings.length), (2, 0));
      await t.add([rec(2, 1766000120)], now: 1766000200);
      expect((await t.allMinutes()).last.time, 1766000120);
    });
  });

  group('days', () {
    test('a night belongs to the day it ends, also when the clocks change', () {
      final start = DateTime(2026, 12, 22, 23, 10),
          minutes = [
            for (var i = 0; i < 470; i++)
              LogRecord(
                index: i,
                time: unixOf(start) + i * 60,
                hrX10: 560,
                rmssdMs: 45,
                tempC100: 3340,
                steps: 0,
                confidence: 90,
                flags: Flag.worn | Flag.asleep,
              ),
          ];
      final h = History(minutes, const Goals());
      expect(h.nightOf(DateTime(2026, 12, 23))!.night.asleep, 470);
      expect(h.nightOf(DateTime(2026, 12, 23))!.stage!.length, 470);
      expect(h.nightOf(DateTime(2026, 12, 23))!.stage, isNot(contains(Stage.awake)));
      expect((about(97), about(4), about(121)), ('1 h 40 min', '0 min', '2 h'));
      expect(h.nightOf(DateTime(2026, 12, 22)), isNull);
      expect(addDays(DateTime(2026, 3, 1), -1), DateTime(2026, 2, 28));
    });
    test('effort counts only worn minutes', () {
      final day = DateTime(2026, 12, 23);
      LogRecord r(int i, int flags) =>
          LogRecord(index: i, time: unixOf(day) + i * 60, hrX10: 1200, rmssdMs: 0, tempC100: 3300, steps: 90, confidence: 90, flags: flags);
      final h = History([for (var i = 0; i < 40; i++) r(i, i < 30 ? Flag.worn : 0)], const Goals());
      expect(h.dayView(day).zoneMinutes, [0, 30, 0, 0, 0]);
      expect(h.dayView(day).effortScore, effort([0, 30, 0, 0, 0]));
      expect(h.dayView(DateTime(2026, 12, 20)).effortScore, isNull);
    });
    test('steps of the day: also without a clear pulse, not on the charger, and none is not the same as no data', () {
      final day = DateTime(2026, 12, 23);
      LogRecord r(int i, int steps, int flags) =>
          LogRecord(index: i, time: unixOf(day) + i * 60, hrX10: 0, rmssdMs: 0, tempC100: 3300, steps: steps, confidence: 0, flags: flags);
      final h = History([r(-1, 500, Flag.worn), r(0, 100, Flag.worn), r(1, 90, 0), r(2, 7, Flag.charging), r(1440, 0, Flag.worn)], const Goals());
      expect(h.dayView(day).steps, 190);
      final late = History([r(0, 5, 0), r(59, 6, 0), r(60, 7, 0), r(1439, 8, 0)], const Goals()).dayView(day).stepsByHour;
      expect((late.length, late[0], late[1], late[23], late.reduce((a, b) => a + b)), (24, 11, 7, 8, 26));
      expect(h.dayView(addDays(day, 1)).steps, 0);
      expect(h.dayView(DateTime(2026, 12, 20)).steps, isNull);
      expect(stepsLeft(7999, 8000), '1 to go to your goal of 8,000');
      expect((stepsLeft(8000, 8000), stepsLeft(12000, 8000)), ('You reached your goal of 8,000', 'You reached your goal of 8,000'));
      expect((thousands(0), thousands(950), thousands(4210), thousands(12480)), ('0', '950', '4,210', '12,480'));
    });
    test('the curve is the mean of five minutes and has a gap when the band was off', () {
      LogRecord r(int t, int hr) => LogRecord(index: 0, time: t, hrX10: hr, rmssdMs: 0, tempC100: 0, steps: 0, confidence: 0, flags: 0);
      final c = HeartCurve.of([for (var i = 0; i < 5; i++) r(1000 + i * 60, 600 + i * 10), for (var i = 0; i < 5; i++) r(9000 + i * 60, 800)]);
      expect(c.points.first, (1120, 62.0));
      expect(c.points.where((p) => p.$2 == null), isNotEmpty);
      expect((c.lowest!.$2, c.highest!.$2), (62.0, 80.0));
    });
    test('shown points always add up to the score', () {
      final r = math.Random(4);
      for (var i = 0; i < 5000; i++) {
        final p = [60.0, 28 * r.nextDouble() - 14, 16 * r.nextDouble() - 8, 8 * r.nextDouble() - 4], s = p.reduce((a, b) => a + b).round();
        expect(readyPoints(p, s).reduce((a, b) => a + b), s, reason: '$p');
      }
    });
  });

  test('words', () {
    final empty = History(const [], const Goals()).dayView(DateTime(2026, 12, 25));
    expect(todaySentence(empty, hasBand: true, downloading: true), startsWith('Your days are on their way'));
    expect(todaySentence(empty, hasBand: true), startsWith('There is no sleep from last night'));
    final now = DateTime(2026, 12, 25, 12);
    expect(ago(now.subtract(const Duration(seconds: 20)), now), 'Last synced just now');
    expect(ago(now.subtract(const Duration(minutes: 14)), now), 'Last synced 14 minutes ago');
    expect(ago(DateTime(2026, 12, 25, 8, 5), now), 'Last synced at 08:05');
    expect(ago(DateTime(2026, 12, 24, 22), now), 'Last synced yesterday at 22:00');
    expect((hours(432), hoursShort(432), hours(9), clockMinutes(405)), ('7 h 12 min', '7:12', '9 min', '06:45'));
    expect((signed(0.04, 1), signed(-0.21, 1), signed(11)), ('0.0', '\u22120.2', '+11'));
  });

  test('exports', () {
    final e = EcgRecording(time: 1766000000, bpm: 62, simulated: true, microvolts: [for (var i = 0; i < 7500; i++) (1000 * math.sin(i / 20)).round()]);
    final pdf = latin1.decode(ecgPdf(e));
    expect(pdf, startsWith('%PDF-1.4'));
    expect(pdf, contains('MADE-UP SIGNAL, NOT A PERSON'));
    final x = int.parse(pdf.split('startxref\n').last.split('\n').first);
    expect(pdf.substring(x, x + 4), 'xref');
    for (final (i, l) in pdf.substring(x).split('\n').sublist(3, 9).indexed) {
      expect(pdf.substring(int.parse(l.substring(0, 10))), startsWith('${i + 1} 0 obj'));
    }
    expect(ecgCsv(e).split('\n').length, 7502);
    final csv = minutesCsv([const LogRecord(index: 0, time: 1766000040, hrX10: 0, rmssdMs: 0, tempC100: 3312, steps: 3, confidence: 0, flags: 10)]);
    expect(csv.split('\n')[1], '2025-12-17T19:34:00Z,,,33.12,3,0,1,0,0,1');
    // 0 is not known, not a skin at the freezing point
    final cold = minutesCsv([const LogRecord(index: 0, time: 1766000040, hrX10: 620, rmssdMs: 40, tempC100: 0, steps: 3, confidence: 90, flags: 2)]);
    expect(cold.split('\n')[1], '2025-12-17T19:34:00Z,62.0,40,,3,90,1,0,0,0');
  });

  test('the alarm goes to the next time it is due', () async {
    var now = DateTime(2026, 12, 25, 6);
    final m = await model(DemoRadio(days: 1), clock: () => now);
    await m.setAlarms(const [Alarm(405)]);
    expect(m.nextAlarm, DateTime(2026, 12, 25, 6, 45));
    now = DateTime(2026, 12, 25, 6, 45);
    expect(m.nextAlarm, DateTime(2026, 12, 26, 6, 45));
  });
}
