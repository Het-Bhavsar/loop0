import 'dart:async';
import 'dart:math' as math;
import 'dart:typed_data';

import 'package:loop0/loop0.dart';

import 'radio.dart';
import 'store.dart';

/// A made-up band inside the app, to look around without hardware. It speaks the real protocol and marks every value as simulated.
class DemoRadio implements BandRadio {
  DemoRadio({
    DateTime Function()? clock,
    this.days = 24,
    this.charging = false,
    this.onSkin = false,
    this.finger = true,
    this.battery = 64,
    this.speed = 1,
    this.hum = 0,
    int? born,
  }) : _start = born,
       clock = clock ?? DateTime.now;

  /// The made-up band of this phone, with the same log as last time.
  static Future<DemoRadio> of(Store store, {DateTime Function()? clock}) async {
    if (store.settings['born'] == null) {
      if (store.settings.isNotEmpty) await store.deleteAll(); // made-up minutes of a log that is not coming back
      await store.set({'band': 'demo', 'alarmOn': true, 'born': (clock ?? DateTime.now)().millisecondsSinceEpoch ~/ 60000});
    }
    return DemoRadio(clock: clock, born: store.settings['born'] as int);
  }

  final DateTime Function() clock;
  final int days;
  bool charging, onSkin, finger;
  int battery;

  /// where the made-up band is worn: on the right wrist a real one sends the ECG upside down
  bool Function() rightWrist = () => false;

  /// for tests: a band that takes new firmware
  UpdateLink? update;

  /// for tests: 50 Hz hum on the ECG, in microvolts
  final int hum;

  /// for tests: how much faster than real time the live signals run
  final int speed;
  final int? _start;

  /// The minute the log begins to grow. The app keeps it, or the log would begin anew with every start and never show a new day.
  late final int born = _start ?? clock().millisecondsSinceEpoch ~/ 60000;

  @override
  Future<RadioState> prepare() async => RadioState.ready;
  @override
  Stream<FoundBand> search() async* {
    await Future<void>.delayed(const Duration(milliseconds: 700));
    yield const FoundBand('demo', -48);
  }

  @override
  BandLink band(String id) => _DemoLink(this);

  int get _count => days * 1440 + clock().millisecondsSinceEpoch ~/ 60000 - born;

  /// Minute [i] of the log. The same minute always gives the same values.
  LogRecord minute(int i) {
    final unix = (born - days * 1440 + i) * 60, at = DateTime.fromMillisecondsSinceEpoch(unix * 1000);
    final m = at.hour * 60 + at.minute, day = DateTime.utc(at.year, at.month, at.day).millisecondsSinceEpoch ~/ 86400000;
    final r = math.Random(i);
    double noise(double s) => s * (r.nextDouble() + r.nextDouble() + r.nextDouble() - 1.5);
    // the evening belongs to the night that ends tomorrow
    final n = m > 720 ? day + 1 : day, mood = math.sin(n * 1.7), into = (m > 720 ? m - 1386 : m + 54) - (n * 13) % 25;
    final asleep = into >= 0 && (m > 720 || m < 401 + (n * 7) % 22), up = asleep && into > 200 + n % 40 && into < 204 + n % 40 + n % 6;
    final run = m - 1085, runs = day % 3 != 0 && run >= 0 && run < 32, walk = (m > 505 && m < 530) || (m > 1050 && m < 1072);
    var hr = 71 + 3 * mood + 6 * math.sin(m * .021) + noise(3);
    if (asleep) hr = 63 - 9 * math.sin(math.pi * math.min(1, into / 470)) + 2.4 * mood + noise(1.6) + (up ? 9 : 0);
    if (walk) hr = 92 + noise(4);
    if (runs) hr = 104 + 36 * math.sin((run + 3) * math.pi / 38) + noise(2);
    return LogRecord(
      index: i,
      time: unix,
      hrX10: (hr * 10).round(),
      rmssdMs: runs || walk ? 0 : math.max(12, (asleep ? 47 - 5 * mood + 5 * math.sin(into * .02) : 33) + noise(5)).round(),
      tempC100: (asleep ? 3345 + 14 * math.sin(n * 2.3) + noise(12) : 3260 + noise(30)).round(),
      steps: runs ? 158 : (walk ? 104 : (up ? 11 : (asleep ? 0 : (m % 9 == 0 ? 14 : 0)))),
      confidence: runs ? 62 : 91,
      flags: Flag.worn | Flag.simulated | (asleep && !up ? Flag.asleep : 0) | (runs || walk || up || (asleep && (into < 6 || i % 53 < 2)) ? Flag.moving : 0),
    );
  }
}

class _DemoLink implements BandLink {
  _DemoLink(this.radio);
  @override
  UpdateLink? get update => radio.update;
  final DemoRadio radio;
  void Function(Uint8List)? _out;
  Timer? _tick;
  int _stream = 0, _ms = 0, _seq = 0;

  /// ECG: 0 off, 1 waiting for the finger, 2 recording
  int _ecg = 0, _ecgFrom = 0, _ecgMs = 0, _ecgSent = 0;

  /// blood oxygen: when it began, or null
  int? _oxygenFrom;

  @override
  Future<void> link() async {}
  @override
  Future<void> open(void Function(Uint8List) onFrame, void Function() onClose) async {
    _out = onFrame;
  }

  @override
  Future<void> close() async {
    _tick?.cancel();
    _out = null;
  }

  void _event(int kind, Uint8List payload) => _out?.call(Frame(kind, _seq = (_seq + 1) & 255, payload).encode());
  int get _flags => Flag.simulated | (radio.charging ? Flag.charging : Flag.worn);

  @override
  Future<void> send(Uint8List raw) async {
    final f = Frame.decode(raw)!;
    void reply(int status, [List<int> data = const []]) =>
        scheduleMicrotask(() => _out?.call(Frame(f.kind | replyBit, f.seq, Uint8List.fromList([status, ...data])).encode()));
    final p = ByteData.sublistView(f.payload), count = radio._count;
    switch (f.kind) {
      case Cmd.getInfo:
        reply(
          Status.ok,
          Info(
            protocol: protocolVersion,
            fwMajor: 0,
            fwMinor: 0,
            flags: _flags,
            batteryPct: radio.battery,
            uptimeS: 60,
            logCount: count,
            time: radio.clock().millisecondsSinceEpoch ~/ 1000,
          ).pack(),
        );
      case Cmd.stream:
        _stream = f.payload[0];
        reply(Status.ok);
        _run();
      case Cmd.logInfo:
        reply(Status.ok, (ByteData(8)..setUint32(4, count, Endian.little)).buffer.asUint8List());
      case Cmd.logRead:
        final from = p.getUint32(0, Endian.little), to = math.min(count, from + p.getUint32(4, Endian.little));
        reply(Status.ok);
        scheduleMicrotask(() {
          for (var i = from; i < to; i++) {
            _event(Evt.logRecord, radio.minute(i).pack());
          }
          _event(Evt.logEnd, (ByteData(4)..setUint32(0, to, Endian.little)).buffer.asUint8List());
        });
      case Cmd.ecgStart:
        if (radio.charging) return reply(Status.refusedCharging);
        if (radio.onSkin) return reply(Status.frameOnSkin);
        reply(Status.ok);
        _ecg = 1;
        _ecgFrom = _ms;
        _ecgMs = f.payload[0] * 1000;
        _ecgSent = 0;
        _run();
      case Cmd.ecgStop:
        _ecg = 0;
        reply(Status.ok);
      case Cmd.spo2Start:
        if (radio.charging) return reply(Status.refusedCharging);
        if (_ecg != 0 || _oxygenFrom != null) return reply(Status.busy);
        reply(Status.ok);
        _oxygenFrom = _ms;
        _run();
      case Cmd.spo2Stop:
        _oxygenFrom = null;
        reply(Status.ok);
      case Cmd.rawInfo || Cmd.rawRead || Cmd.rawErase || Cmd.logErase:
        reply(Status.noSensor);
      default:
        reply(Status.ok);
    }
  }

  void _run() {
    final on = _stream != 0 || _ecg != 0 || _oxygenFrom != null;
    if (!on) {
      _tick?.cancel();
      _tick = null;
    } else {
      _tick ??= Timer.periodic(const Duration(milliseconds: 40), (_) {
        for (var i = 0; i < radio.speed; i++) {
          _step();
        }
      });
    }
  }

  static double _bump(double x, double c, double w, double h) => h * math.exp(-0.5 * math.pow((x - c) / w, 2));

  void _step() {
    _ms += 40;
    const rr = 60 / 62;
    final s = _ms / 1000;
    if (_stream & StreamBit.ppg != 0) {
      final phase = (s % rr) / rr, light = 200000 - 1500 * (_bump(phase, .18, .09, 1) + _bump(phase, .48, .12, .35));
      _event(
        Evt.ppg,
        (ByteData(8)
              ..setUint32(0, _ms, Endian.little)
              ..setUint32(4, light.round(), Endian.little))
            .buffer
            .asUint8List(),
      );
    }
    if (_stream & StreamBit.vitals != 0 && _ms % 1000 == 0) {
      _event(
        Evt.vitals,
        Vitals(
          time: radio.clock().millisecondsSinceEpoch ~/ 1000,
          hrX10: [620, 612, 618, 630][_ms ~/ 4000 % 4],
          rmssdMs: 48,
          tempC100: 3352,
          steps: 4210,
          confidence: 91,
          batteryPct: radio.battery,
          flags: _flags,
        ).pack(),
      );
    }
    if (_oxygenFrom case final from? when (_ms - from) % 1000 == 0) {
      final done = _ms - from >= 35000;
      if (done) _oxygenFrom = null;
      _event(
        Evt.spo2,
        Spo2Event(
          time: radio.clock().millisecondsSinceEpoch ~/ 1000,
          spo2X10: done ? 972 : 0,
          ratioX1000: done ? 512 : 0,
          perfusionX1000: done ? 1010 : 0,
          state: radio.charging ? Spo2State.charger : (done ? Spo2State.done : Spo2State.measuring),
          progressPct: (_ms - from) ~/ 350,
        ).pack(),
      );
      if (radio.charging) _oxygenFrom = null;
    }
    if (_ecg == 1 && radio.finger && _ms - _ecgFrom >= 2200) {
      _ecg = 2;
      _ecgFrom = _ms;
      _event(Evt.ecgState, Uint8List.fromList([EcgState.recording]));
    } else if (_ecg == 1 && _ms - _ecgFrom >= 10000) {
      _ecg = 0;
      _event(Evt.ecgState, Uint8List.fromList([EcgState.noFinger]));
    } else if (_ecg == 2) {
      while (_ecgSent + 32 <= (_ms - _ecgFrom) ~/ 4) {
        final d = ByteData(64), r = math.Random(_ecgSent);
        for (var i = 0; i < 32; i++) {
          final t = ((_ecgSent + i) / 250) % rr;
          final v =
              (radio.rightWrist() ? -1 : 1) *
              (_bump(t, .1, .02, .12) + _bump(t, .175, .008, -.12) + _bump(t, .2, .01, 1) + _bump(t, .225, .009, -.22) + _bump(t, .42, .045, .28));
          d.setInt16(i * 2, (1000 * v + radio.hum * math.sin(math.pi * .4 * (_ecgSent + i) + .7) + 14 * (r.nextDouble() - .5)).round(), Endian.little);
        }
        _ecgSent += 32;
        _event(Evt.ecg, d.buffer.asUint8List());
      }
      if (_ms - _ecgFrom >= _ecgMs) {
        _ecg = 0;
        _event(Evt.ecgState, Uint8List.fromList([EcgState.finished]));
      }
    }
    _run();
  }
}
