import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'dart:typed_data';

import 'package:loop0/loop0.dart';
import 'package:test/test.dart';

Matcher refused(String code) => throwsA(isA<BandError>().having((e) => e.code, 'code', code));

/// A band in memory. [drop] = true: that frame is lost. The same as in the Python and JavaScript tests.
class Fake implements Transport {
  Fake({this.drop, this.minutes = 200, this.broken = false});
  final bool Function(int kind, int count, Uint8List payload)? drop;
  final int minutes;
  final bool broken;
  late void Function(Uint8List) on;
  late void Function() gone;
  final asked = <(int, int)>[];
  final Map<int, int> _sent = {};
  int _seq = 250;

  void event(int kind, List<int> payload) {
    final d = Uint8List.fromList(payload), i = _sent[kind] = (_sent[kind] ?? 0) + 1, f = Frame(kind, _seq++ & 255, d).encode();
    if (drop == null || !drop!(kind, i, d)) on(f);
  }

  @override
  Future<void> open(void Function(Uint8List) onFrame, void Function() onClose) async {
    on = onFrame;
    gone = onClose;
  }

  @override
  Future<void> close() async {}
  @override
  Future<void> send(Uint8List raw) async {
    if (broken) throw const FileSystemException('GATT write failed');
    final f = Frame.decode(raw)!, reply = BytesBuilder()..addByte(0);
    if (f.kind == Cmd.logInfo) reply.add((ByteData(8)..setUint32(4, minutes, Endian.little)).buffer.asUint8List());
    on(Frame(f.kind | replyBit, f.seq, reply.toBytes()).encode());
    if (f.kind == Cmd.logRead) {
      final d = ByteData.sublistView(f.payload), from = d.getUint32(0, Endian.little), to = (from + d.getUint32(4, Endian.little)).clamp(0, minutes);
      asked.add((from, to));
      scheduleMicrotask(() {
        for (var i = from; i < to; i++) {
          event(
            Evt.logRecord,
            LogRecord(index: i, time: 1766361600 + 60 * i, hrX10: 600, rmssdMs: 0, tempC100: 3300, steps: 0, confidence: 90, flags: 2).pack(),
          );
        }
        event(Evt.logEnd, [0, 0, 0, 0]);
      });
    }
    if (f.kind == Cmd.ecgStart) {
      Timer.run(() {
        event(Evt.ecgState, [EcgState.recording]);
        for (var i = 0; i < 40; i++) {
          event(Evt.ecg, Int16List.fromList([for (var k = 0; k < 32; k++) 32 * i + k]).buffer.asUint8List());
        }
        event(Evt.ecgState, [EcgState.finished]);
      });
    }
  }
}

void main() {
  Future<(Band, Fake)> band({bool Function(int, int, Uint8List)? drop, int idleMs = 300, bool broken = false}) async {
    final t = Fake(drop: drop, broken: broken), b = Band(t, idle: Duration(milliseconds: idleMs));
    await b.connect();
    return (b, t);
  }

  test('records lost on the way are asked for again', () async {
    var (b, t) = await band(drop: (k, i, _) => k == Evt.logRecord && const [5, 6, 90].contains(i));
    expect((await b.sync()).map((r) => r.index), [for (var i = 0; i < 200; i++) i]);
    expect(b.missing, isEmpty);
    expect(t.asked, [(0, 200), (4, 90)]);
    expect([(await b.sync(since: 150)).length, (await b.sync(since: 200)).length, (await b.sync(since: 5000)).length], [50, 0, 200]);
    (b, _) = await band(drop: (k, _, d) => k == Evt.logRecord && d[0] == 7); // damaged in the band's own memory
    expect((await b.sync()).length, 199);
    expect(b.missing, [7]);
    (b, _) = await band(drop: (k, i, _) => k == Evt.logEnd && i == 1);
    expect((await b.sync()).length, 200, reason: 'only the end was lost');
  });

  test('a download that falls silent ends, also while live readings go on', () async {
    final (b, t) = await band(drop: (k, i, _) => k == Evt.logEnd || k == Evt.logRecord && i > 3);
    final chat = Timer.periodic(const Duration(milliseconds: 50), (_) => t.event(Evt.vitals, Uint8List(Vitals.size)));
    await expectLater(b.sync(), refused('TIMEOUT'));
    chat.cancel();
  }, timeout: const Timeout(Duration(seconds: 5)));

  test("the transport's own error comes as BandError, with the cause", () async {
    final (b, _) = await band(broken: true);
    await expectLater(
      b.info(),
      throwsA(isA<BandError>().having((e) => e.code, 'code', 'LINK_FAILED').having((e) => e.cause, 'cause', isA<FileSystemException>())),
    );
  });

  Future<(List<int?>, int)> record(bool Function(int, int, Uint8List) drop) async {
    final (b, t) = await band(drop: drop);
    final uv = <int?>[], end = Completer<int>();
    b.events.listen((e) {
      if (e is EcgSamples) uv.addAll([...List.filled(e.missing, null), ...e.microvolts]);
      if (e is EcgStateEvent && e.state != EcgState.recording) end.complete(e.missing);
    });
    t.event(Evt.vitals, Uint8List(Vitals.size));
    await b.startEcg(5);
    return (uv, await end.future);
  }

  test('lost ECG blocks leave a gap of their length', () async {
    final (uv, end) = await record((k, i, _) => k == Evt.ecg && const [12, 13, 40].contains(i));
    expect(uv, [for (var i = 0; i < 39 * 32; i++) i >= 352 && i < 416 ? null : i]);
    expect(end, 32);
    expect((await record((k, i, _) => k == Evt.ecg && i == 1)).$1.take(33), [...List.filled(32, null), 32], reason: 'the first block');
    expect((await record((k, i, _) => k == Evt.ecgState && i == 1)).$1.first, 0, reason: 'only the note that it runs was lost');
  });

  test('motion', () async {
    final (b, t) = await band();
    final got = <MotionSample>[];
    b.events.listen((e) => e is MotionSample ? got.add(e) : null);
    t.event(Evt.motion, const MotionEvent(uptimeMs: 1234, x: 4096, y: -2048, z: 0).pack());
    expect((got.single.ms, got.single.x, got.single.y, got.single.z), (1234, 1.0, -0.5, 0.0));
  });

  test('nights with a restart, as in the Python SDK', () {
    for (final c in ((jsonDecode(File('../restarts.json').readAsStringSync()) as Map)['cases'] as List).cast<Map<String, dynamic>>()) {
      final log = [
        for (final (i, e) in (c['log'] as List).cast<List<dynamic>>().indexed)
          LogRecord(index: i, time: e[0] as int, hrX10: e[1] as int, rmssdMs: e[2] as int, tempC100: 0, steps: 0, confidence: 0, flags: e[3] as int),
      ];
      final n = night(log), o = c['night'] as Map<String, dynamic>?;
      expect(
        n == null ? null : [n.start, n.end, n.asleep, n.inBed, n.hrv, n.rest],
        o == null ? null : [o['start'], o['end'], o['asleep_min'], o['in_bed_min'], o['hrv_ms'], o['rest_bpm']],
        reason: '${c['name']}',
      );
      if (n != null) expect(stages(log, n)!.map((s) => s.index), c['stages'], reason: '${c['name']}');
    }
  });
}
