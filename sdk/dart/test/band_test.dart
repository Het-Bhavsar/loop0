import 'dart:io';
import 'dart:math';
import 'dart:async';
import 'dart:convert';
import 'dart:math' as math;
import 'dart:typed_data';

import 'package:loop0/loop0.dart';
import 'package:test/test.dart';

import 'simulated_band.dart';

Matcher refused(String code) => throwsA(isA<BandError>().having((e) => e.code, 'code', code));

class _Silent implements Transport {
  late void Function() lost;
  late void Function(Uint8List) frame;
  @override
  Future<void> open(void Function(Uint8List) onFrame, void Function() onClose) async {
    frame = onFrame;
    lost = onClose;
  }

  @override
  Future<void> send(Uint8List f) async {}
  @override
  Future<void> close() async {}
}

void main() {
  Future<Band> band([List<String> a = const ['20', '0', '0'], Map<String, String> environment = const {}]) async {
    final b = Band(SimulatedBand(a, environment));
    await b.connect();
    addTearDown(b.close);
    return b;
  }

  test('frames', () {
    expect(crc16(ascii.encode('123456789')), 0x29B1);
    expect(crc32(ascii.encode('123456789')), 0xCBF43926);
    final f = Frame(3, 200, Uint8List.fromList([1, 2, 3])).encode();
    expect(Frame.decode(f)!.payload, [1, 2, 3]);
    for (var i = 0; i < f.length; i++) {
      expect(Frame.decode(Uint8List.fromList(f)..[i] ^= 4), isNull, reason: 'byte $i');
    }
    expect(Frame.decode(Uint8List(0)), isNull);
    expect(() => Frame(1, 1, Uint8List(237)).encode(), throwsRangeError);
  });

  test('a reading that ends and another that starts at once: the second runs', () async {
    final b = await band(), late = const Duration(seconds: 8);
    unawaited(b.stream(StreamBit.vitals));
    await b.events.firstWhere((e) => e is VitalsEvent).timeout(late);
    unawaited(b.stream(0));
    unawaited(b.stream(StreamBit.vitals));
    await b.events.where((e) => e is VitalsEvent).take(3).drain<void>().timeout(late);
    await b.stream(0);
    unawaited(b.startEcg(5));
    await b.events.firstWhere((e) => e is EcgSamples).timeout(late);
    unawaited(b.stopEcg());
    final states = b.events.where((e) => e is EcgStateEvent).cast<EcgStateEvent>().map((e) => e.state).take(2).toList();
    await b.startEcg(5);
    expect(await states.timeout(late), [EcgState.recording, EcgState.finished]);
    unawaited(b.startSpo2());
    await b.events.firstWhere((e) => e is OxygenEvent).timeout(late);
    unawaited(b.stopSpo2());
    await b.startSpo2();
    final end = await b.events.firstWhere((e) => e is OxygenEvent && e.reading.state != Spo2State.measuring).timeout(late);
    expect((end as OxygenEvent).reading.state, Spo2State.done);
  });

  test('commands, and what the band refuses', () async {
    final b = await band(), i = await b.info();
    expect((i.protocol, i.logCount, i.flags & Flag.simulated), (protocolVersion, 1440, Flag.simulated));
    await b.setTime();
    await b.haptic(14);
    await b.light([255, 80, 40, 0], ms: 500);
    await b.showBattery();
    await b.setAlarm(DateTime.now().add(const Duration(hours: 1)));
    await b.setAlarm(null);
    await expectLater(b.setAlarm(DateTime.now().add(const Duration(days: 9))), refused('BAD_ARGUMENT'));
    final list = [
      const AlarmEntry(minute: 420, days: 31, effect: 14),
      const AlarmEntry(minute: 570, days: 96, effect: 1),
      const AlarmEntry(minute: 0, days: 0, effect: 123),
    ];
    // Friday 15 January 2027, 08:00 UTC: 03:00 in New York
    await b.setTime(DateTime.fromMillisecondsSinceEpoch(1800000000000), const Duration(hours: -5));
    final a = await b.setAlarms(list);
    expect((a.next, a.rings), (1800000000 + 4 * 3600, false));
    expect([for (final x in (await b.alarms()).alarms) (x.minute, x.days, x.effect)], [(420, 31, 14), (570, 96, 1), (0, 0, 123)]);
    await expectLater(b.setAlarms([const AlarmEntry(minute: 1440, days: 1, effect: 1)]), refused('BAD_ARGUMENT'));
    expect((await b.alarms()).alarms.length, 3);
    expect(((await b.setAlarms([])).alarms.length, (await b.alarms()).next), (0, 0));
    await expectLater(b.haptic(0), refused('BAD_ARGUMENT'));
    await expectLater((await band(['20', '1', '0'])).startEcg(5), refused('REFUSED_CHARGING'));
    await expectLater((await band(['20', '0', '1'])).startEcg(5), refused('FRAME_ON_SKIN'));
    expect(b.damaged, 0);
  });

  test('a restart is answered first, then the link ends', () async {
    final b = await band(), gone = b.events.firstWhere((e) => e is Disconnected);
    await b.restart();
    expect(b.isOpen, isTrue);
    await gone.timeout(const Duration(seconds: 8));
    await expectLater(b.info(), refused('DISCONNECTED'));
  });

  test('live pulse', () async {
    final b = await band(), v = <Vitals>[], light = <PpgSample>[];
    HrvEvent? h;
    final done = Completer<void>();
    b.events.listen((e) {
      if (e is VitalsEvent) v.add(e.vitals);
      if (e is PpgSample) light.add(e);
      if (e is VariabilityEvent) h = e.hrv;
      if (h != null && v.length > 25 && !done.isCompleted) done.complete();
    });
    await b.stream(StreamBit.vitals | StreamBit.ppg);
    await done.future;
    await b.stream(0);
    expect(v.last.hrX10 / 10, closeTo(62, 4));
    expect(h!.hrX10 / 10, closeTo(62, 2));
    expect(light[1].ms - light[0].ms, 40);
  });

  test('download and the night', () async {
    final b = await band(), seen = <(int, int)>[], r = await b.sync(onProgress: (a, t) => seen.add((a, t)));
    expect((r.length, r.last.index, seen.last), (1440, 1439, (1440, 1440)));
    expect((await b.sync(since: 1400)).length, 40);
    expect((await b.sync(since: 100, count: 7)).map((x) => x.index), [100, 101, 102, 103, 104, 105, 106]);
    expect(LogRecord.unpack(r[700].pack()).pack(), r[700].pack());
    expect(r[700].pack().length, LogRecord.size);
    expect((await b.sync(since: 1440)).length, 0);
    expect((await b.sync(since: 99999)).length, 1440, reason: 'another band, or an erased log: start again');
    final n = night(r)!;
    expect((n.asleep, n.inBed, n.start), (472, 479, r[120].time));
    expect(n.hrv, inInclusiveRange(45, 75));
    expect(n.rest, inInclusiveRange(48, 56));
    expect(night(r.sublist(0, 120)), isNull);
    await b.eraseLog();
    expect(await b.sync(), isEmpty);
  });

  test('blood oxygen, and its raw light', () async {
    final b = await band(), seen = <Spo2Event>[], done = Completer<void>();
    b.events.listen((e) {
      if (e is! OxygenEvent) return;
      seen.add(e.reading);
      if (e.reading.state != Spo2State.measuring) done.complete();
    });
    while ((await b.rawInfo()).state != 2) {
      await Future<void>.delayed(const Duration(milliseconds: 20));
    }
    await b.startSpo2();
    await expectLater(b.startSpo2(), refused('BUSY'));
    await done.future;
    expect(seen.last.state, Spo2State.done);
    expect(seen.last.spo2X10 / 10, closeTo(97, 2));
    expect(seen.where((x) => x.state == Spo2State.measuring).every((x) => x.spo2X10 == 0), isTrue, reason: 'no number before the end');
    final light = <(double, int, int)>[];
    await b.rawSync(onPage: (p) => light.addAll(p.redIr));
    expect(light.length, inInclusiveRange(840, 890));
    await expectLater((await band(['20', '1', '0'])).startSpo2(), refused('REFUSED_CHARGING'));
  });

  test('ECG and raw signals', () async {
    final b = await band(), uv = <int>[], states = <int>[], done = Completer<void>();
    b.events.listen((e) {
      if (e is EcgSamples) uv.addAll(e.microvolts);
      if (e is EcgStateEvent) {
        states.add(e.state);
        if (e.state != EcgState.recording) done.complete();
      }
    });
    // just after its start the band scans the raw flash, and stores no raw signals until that is done
    while ((await b.rawInfo()).state != 2) {
      await Future<void>.delayed(const Duration(milliseconds: 20));
    }
    await b.startEcg(5);
    await done.future;
    expect(states, [EcgState.recording, EcgState.finished]);
    expect(uv.length, inInclusiveRange(1180, 1280));
    expect(uv.reduce(math.max), greaterThan(800));
    expect(ecgRate(uv), closeTo(62, 3));
    final pages = <RawSignals>[], n = await b.rawSync(onPage: pages.add);
    expect(n, pages.length);
    expect(pages, isNotEmpty);
    expect(pages.fold(0, (a, p) => a + p.ecg.length), closeTo(uv.length, 64));
    final ppg = [for (final p in pages) ...p.ppg];
    for (var i = 1; i < ppg.length; i++) {
      expect(ppg[i].$1 - ppg[i - 1].$1, closeTo(0.04, 0.001));
    }
    await b.rawErase();
    expect(await b.rawSync(onPage: pages.add), 0);
  });

  test('short packets, as on some phones', () async {
    final b = await band(['20', '0', '0'], {'LOOP0_FRAME_MAX': '182'});
    while ((await b.rawInfo()).state != 2 || (await b.rawInfo()).next < 2) {
      await Future<void>.delayed(const Duration(milliseconds: 50));
    }
    expect(await b.rawSync(onPage: (_) {}), greaterThan(1));
  });

  test('beats in an ECG', () {
    List<int> wave(double bpm, {int noise = 10, int peak = 1000, double drift = 0}) {
      final r = math.Random(1);
      return [
        for (var i = 0; i < 7500; i++)
          () {
            final s = (i / 250) % (60 / bpm);
            double g(double c, double w, double h) => h * math.exp(-0.5 * math.pow((s - c) / w, 2));
            return (peak * (g(.1, .02, .12) + g(.2, .01, 1) + g(.42, .045, .28)) + drift * math.sin(i / 400) + noise * (r.nextDouble() * 2 - 1)).round();
          }(),
      ];
    }

    for (final bpm in [42.0, 62.0, 95.0, 140.0]) {
      expect(ecgRate(wave(bpm)), closeTo(bpm, 2));
      expect(ecgRate(wave(bpm, noise: 60, drift: 700)), closeTo(bpm, 2));
      expect(ecgRate([for (final v in wave(bpm)) -v]), closeTo(bpm, 2));
    }
    expect(ecgRate(wave(62, peak: 0, noise: 5)), isNull, reason: 'flat');
    expect(ecgRate(wave(62, peak: 0, noise: 900)), isNull, reason: 'noise only');
    expect(ecgRate(wave(62).sublist(0, 500)), isNull, reason: 'too short');
  });

  test('alarm list trusts the firmware count, not leftover bytes', () async {
    final t = _Silent(), b = Band(t);
    await b.connect();
    addTearDown(b.close);
    final info = AlarmsInfo(next: 0, rings: 0, count: 2).pack();
    final entries = [
      const AlarmEntry(minute: 1, days: 1, effect: 1).pack(),
      const AlarmEntry(minute: 2, days: 2, effect: 2).pack(),
    ];
    // a trailing, undeclared 4 bytes: a future protocol field, or an un-trimmed transport
    final junk = Uint8List.fromList([9, 9, 9, 9]), replyFuture = b.alarms();
    await Future<void>.delayed(const Duration(milliseconds: 5));
    t.frame(Frame(Cmd.alarms | replyBit, 1, Uint8List.fromList([Status.ok, ...info, ...entries[0], ...entries[1], ...junk])).encode());
    expect((await replyFuture).alarms.length, 2);
  });

  test('a band that goes away or stays silent', () async {
    final t = _Silent(), b = Band(t, timeout: const Duration(milliseconds: 50));
    await b.connect();
    await expectLater(b.info(), refused('TIMEOUT'));
    final gone = expectLater(b.info(), refused('DISCONNECTED'));
    await Future<void>.delayed(const Duration(milliseconds: 5));
    t.lost();
    await gone;
    await expectLater(b.info(), refused('DISCONNECTED'));
    t.frame(Uint8List.fromList([1, 2, 3]));
    expect(b.damaged, 1);
    final killed = await band(), download = expectLater(killed.sync(), refused('DISCONNECTED'));
    await killed.close();
    await download;
  });

  test('scores match the other SDKs', () {
    // the sample day, worked out with the Python SDK
    final r = ready(hrv: 48, hrvNights: [45, 44, 46, 45, 47, 43, 45], rest: 54, restNights: [55, 55, 56, 54, 55, 56, 55], asleep: 432, need: 465)!;
    expect(r.score, (60 + r.variability + r.restingHeart + r.sleep).round());
    expect(r.variability, greaterThan(0));
    expect(ready(hrv: 48, hrvNights: [45, 45, 45, 45, 45, 45], rest: 54, restNights: [55, 55, 55, 55, 55, 55], asleep: 432, need: 465), isNull);
    expect(zones([94, 95, 114, 133, 152, 171, 190, 200], 190), [1, 1, 1, 1, 3]);
    expect(effort([46, 18, 6, 0, 0]), 43);
    expect(sleepScore(asleep: 432, need: 465, inBed: 461), 93);
    expect(sleepScore(asleep: 0, need: 465, inBed: 0), isNull);
    expect(sleepScore(asleep: 255, need: 480, inBed: 255), 63, reason: 'exactly 62.5: halves go up in all three kits');
  });

  test('scores match the Python SDK on 300 random days', () async {
    final r = Random(1);
    double between(double a, double b) => a + r.nextDouble() * (b - a);
    final days = [
      for (var i = 0; i < 300; i++)
        {
          'h': [for (var k = 0; k < 14; k++) between(15, 120)],
          'r': [for (var k = 0; k < 14; k++) between(40, 80)],
          'hv': between(10, 140),
          'rs': between(38, 90),
          'a': 100 + r.nextInt(500),
          'n': 400 + r.nextInt(140),
          'b': [for (var k = 0; k < 200; k++) 45 + r.nextInt(150)],
        },
    ];
    const python =
        'import json,sys\nfrom loop0 import scores as s\n'
        'print(json.dumps([[s.ready(c["hv"],c["h"],c["rs"],c["r"],c["a"],c["n"])[0],s.effort(s.zones(c["b"],190)),s.sleep(c["a"],c["n"],c["a"]+20)] for c in json.load(sys.stdin)]))';
    final p = await Process.start('python3', ['-c', python], workingDirectory: '../python');
    p.stdin.write(jsonEncode(days));
    await p.stdin.close();
    final theirs = jsonDecode(await p.stdout.transform(utf8.decoder).join()) as List;
    for (final (i, d) in days.indexed) {
      List<double> list(String k) => (d[k]! as List).cast<double>();
      final mine = [
        ready(
          hrv: d['hv']! as double,
          hrvNights: list('h'),
          rest: d['rs']! as double,
          restNights: list('r'),
          asleep: d['a']! as int,
          need: d['n']! as int,
        )!.score,
        effort(zones([for (final x in d["b"]! as List<int>) x.toDouble()], 190)),
        sleepScore(asleep: d['a']! as int, need: d['n']! as int, inBed: (d['a']! as int) + 20)!,
      ];
      for (var k = 0; k < 3; k++) {
        expect(mine[k], (theirs[i] as List)[k], reason: 'day $i, score $k');
      }
    }
  });
}
