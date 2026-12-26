import 'dart:async';
import 'dart:math' as math;
import 'dart:typed_data';

import 'package:loop0/loop0.dart';
import 'package:loop0_app/model/radio.dart';

/// A band in memory with a clock that can be wrong, forgotten or never told, on a link that can break. For the cases the made-up band never gets into.
class FakeBand implements BandRadio {
  FakeBand(this.now) : _boot = now;

  /// the true time
  int now;
  int _boot;

  /// how far the band's clock is off; null: nobody has told it the time since it started
  int? off;
  final List<LogRecord> log = [];

  /// the true time of every minute in [log]
  final List<int> truth = [];
  int first = 0;
  int get clock => off == null ? now - _boot : now + off!;

  /// The band lives on for [n] minutes and writes one record in each.
  void live(int n, {int flags = Flag.worn, int hr = 600}) {
    for (var i = 0; i < n; i++) {
      now += 60;
      truth.add(now);
      log.add(LogRecord(index: log.length, time: clock, hrX10: hr, rmssdMs: 40, tempC100: 3300, steps: 0, confidence: 90, flags: flags));
    }
  }

  void restart() {
    _boot = now;
    off = null;
  }

  int protocol = protocolVersion, battery = 82, flags = Flag.worn;
  UpdateLink? Function()? update;

  /// every command the band got
  final List<int> asked = [];

  /// called with every command before it is answered; what it throws is what the Bluetooth library throws
  void Function(int kind)? onCommand;

  /// commands that get no answer
  final Set<int> silent = {};

  /// commands that take long the next time, and may then fail in the library
  final Map<int, Completer<void>> late = {};

  /// record numbers that get lost: how often
  final Map<int, int> loses = {};

  /// holds the connection back
  Completer<void>? gate;
  Object? linkError;
  int opened = 0, closed = 0, seq = 0;
  FakeBandLink? up;

  @override
  Future<RadioState> prepare() async => RadioState.ready;
  @override
  Stream<FoundBand> search() => Stream.value(const FoundBand('x', -40));
  @override
  BandLink band(String id) => FakeBandLink(this);

  void event(int kind, List<int> p, {bool lost = false}) {
    final f = Frame(kind, seq++ & 255, Uint8List.fromList(p)).encode();
    if (!lost) up?.on?.call(f);
  }

  /// One block of an ECG with a beat every second. [i] counts the blocks from 0.
  void ecg(int i, {bool lost = false}) {
    final b = ByteData(64);
    for (var k = 0; k < 32; k++) {
      final p = (32 * i + k) % 250;
      b.setInt16(k * 2, p < 5 ? 200 * p : (p < 10 ? 200 * (10 - p) : 0), Endian.little);
    }
    event(Evt.ecg, b.buffer.asUint8List(), lost: lost);
  }

  /// The link breaks.
  void lose() => up?.end();
}

class FakeBandLink implements BandLink {
  FakeBandLink(this.r);
  final FakeBand r;
  void Function(Uint8List)? on;
  void Function()? _gone;
  late final UpdateLink? _update = r.update?.call();
  @override
  UpdateLink? get update => _update;

  @override
  Future<void> link() async {}
  @override
  Future<void> open(void Function(Uint8List) onFrame, void Function() onClose) async {
    if (r.gate case final g?) await g.future;
    if (r.linkError case final e?) throw e;
    on = onFrame;
    _gone = onClose;
    r.up = this;
    r.opened++;
  }

  void end() {
    final g = _gone;
    on = _gone = null;
    if (r.up == this) r.up = null;
    g?.call();
  }

  @override
  Future<void> close() async {
    r.closed++;
    on = _gone = null;
    if (r.up == this) r.up = null;
  }

  static Uint8List _u32(List<int> v) {
    final d = ByteData(v.length * 4);
    for (final (i, x) in v.indexed) {
      d.setUint32(i * 4, x, Endian.little);
    }
    return d.buffer.asUint8List();
  }

  @override
  Future<void> send(Uint8List raw) async {
    if (on == null) throw StateError('no connection');
    final f = Frame.decode(raw)!, d = ByteData.sublistView(f.payload);
    r.asked.add(f.kind);
    r.onCommand?.call(f.kind);
    if (r.silent.contains(f.kind)) return;
    if (r.late.remove(f.kind) case final w?) await w.future;
    void ok([List<int> p = const []]) => scheduleMicrotask(() => on?.call(Frame(f.kind | replyBit, f.seq, Uint8List.fromList([0, ...p])).encode()));
    switch (f.kind) {
      case Cmd.getInfo:
        final i = Info(
          protocol: r.protocol,
          fwMajor: 0,
          fwMinor: 12,
          flags: r.flags,
          batteryPct: r.battery,
          uptimeS: r.now - r._boot,
          logCount: r.log.length,
          time: r.clock,
        ).pack();
        ok(r.protocol < 7 ? i.sublist(0, i.length - 4) : i);
      case Cmd.setTime:
        r.off = d.getUint32(0, Endian.little) - r.now;
        ok();
      case Cmd.logInfo:
        ok(_u32([r.first, r.log.length]));
      case Cmd.logRead:
        ok();
        final a = math.max(r.first, d.getUint32(0, Endian.little)), n = d.getUint32(4, Endian.little);
        scheduleMicrotask(() {
          for (final x in r.log.skip(a).take(n)) {
            final left = r.loses[x.index] ?? 0;
            if (left > 0) r.loses[x.index] = left - 1;
            r.event(Evt.logRecord, x.pack(), lost: left > 0);
          }
          r.event(Evt.logEnd, _u32([math.min(r.log.length, a + n)]));
        });
      default:
        ok();
    }
  }
}
