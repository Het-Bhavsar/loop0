import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'dart:math' as math;

import 'package:flutter/widgets.dart' show SizedBox;
import 'package:flutter_test/flutter_test.dart';
import 'package:loop0/loop0.dart';
import 'package:loop0_app/model/app_model.dart';
import 'package:loop0_app/model/exports.dart';
import 'package:loop0_app/model/history.dart';
import 'package:loop0_app/model/store.dart';
import 'package:loop0_app/screens/ecg.dart';
import 'package:loop0_app/screens/steps.dart';
import 'package:loop0_app/screens/today.dart';
import 'package:loop0_app/words.dart';

import 'fake_band.dart';
import 'walk.dart' show pictures, showScreen, tap;

// Everything the review of December 2026 found in the app, one test each. They all fail on the app as it was then.

final int noon = unixOf(DateTime(2026, 12, 25, 12));
const day = 1440;
Future<void> ms(int n) => Future<void>.delayed(Duration(milliseconds: n));
Future<void> until(bool Function() ok, [int seconds = 60]) async {
  final w = Stopwatch()..start();
  while (!ok()) {
    if (w.elapsed.inSeconds > seconds) fail('waited $seconds s');
    await ms(5);
  }
}

void main() {
  late Directory home;
  setUp(() {
    home = Directory.systemTemp.createTempSync('loop0_repairs');
    exportFolder = () async => Directory('${home.path}/export');
    copiesFolder = () async => Directory('${home.path}/share_plus');
  });
  tearDown(() => home.existsSync() ? home.deleteSync(recursive: true) : null);

  /// how far the phone's clock is off, in seconds
  var phoneOff = 0;
  setUp(() => phoneOff = 0);

  Future<AppModel> model(
    FakeBand r, {
    void Function(bool)? awake,
    Duration limit = const Duration(seconds: 30),
    int Function(int)? zone,
    Duration retry = const Duration(milliseconds: 30),
  }) async {
    final s = Store(Directory('${home.path}/a'), zone: zone);
    await s.load();
    final m = AppModel(
      radio: r,
      store: s,
      clock: () => at(r.now + phoneOff),
      retry: retry,
      ecgLimit: limit,
      oxygenLimit: limit,
      awake: awake ?? (_) {},
      firmware: () async => null,
    );
    addTearDown(() async {
      await m.shut();
      m.dispose();
    });
    return m;
  }

  Future<void> pair(AppModel m, FakeBand r) async {
    await m.pair('x', r.band('x'));
    await until(() => m.syncing == null);
  }

  /// Every stored minute is at its true time, to the minute, and the numbers in [want] are all there.
  void right(AppModel m, FakeBand r, Iterable<int> want) {
    expect(m.store.minutes.map((x) => x.index), want);
    for (final x in m.store.minutes) {
      expect((x.time - r.truth[x.index]).abs(), lessThanOrEqualTo(30), reason: 'minute ${x.index}');
    }
    for (var i = 1; i < m.store.minutes.length; i++) {
      expect(m.store.minutes[i].time, greaterThan(m.store.minutes[i - 1].time));
    }
  }

  group('1 a band that has restarted', () {
    test('minutes from before it was told the time get their date', () async {
      final r = FakeBand(noon)..live(1000), m = await model(r);
      await pair(m, r);
      right(m, r, Iterable.generate(1000));
      expect((m.undated, m.lost), (0, 0));
      r.live(30);
      await m.sync();
      right(m, r, Iterable.generate(1030));
    });
    test('between two connections: nothing is missing and nothing moves twice', () async {
      final r = FakeBand(noon)..live(100), m = await model(r);
      await pair(m, r);
      r
        ..live(50)
        ..restart()
        ..live(700);
      await m.sync();
      right(m, r, Iterable.generate(850));
      await m.sync();
      r.live(5);
      await m.sync();
      right(m, r, Iterable.generate(855));
    });
    test('a run that nobody told the time: counted and said, not dated', () async {
      final r = FakeBand(noon)
        ..live(300)
        ..restart()
        ..live(200);
      final m = await model(r);
      await pair(m, r);
      right(m, r, Iterable.generate(200, (i) => 300 + i));
      expect(m.undated, 300);
      expect(lossWords(m.undated, m.lost), startsWith("300 minutes can't be shown: the band had restarted and didn't know the time"));
      await m.sync();
      expect(m.undated, 300, reason: 'counted once');
      await m.readLosses();
      expect((m.undated, lossWords(0, 0)), (0, null));
    });
    test('the app stops between telling the time and the download', () async {
      final r = FakeBand(noon)..live(400), m = await model(r);
      r.onCommand = (k) => k == Cmd.logRead ? throw Exception('gone') : null;
      await m.pair('x', r.band('x'));
      await until(() => m.syncing == null);
      expect((r.off, m.store.minutes.length), (0, 0));
      await m.shut();
      r
        ..onCommand = null
        ..live(20);
      final n = await model(r);
      n.start();
      await until(() => n.syncedAt != null);
      right(n, r, Iterable.generate(420));
    });
  });

  group('2 a wrong clock', () {
    test('phone 30 days ahead, then put right', () async {
      phoneOff = 30 * 86400;
      final r = FakeBand(noon)..live(200), m = await model(r);
      await pair(m, r);
      r.live(day);
      await m.sync();
      expect(m.store.minutes.length, 200 + day);
      phoneOff = 0;
      r.live(60);
      final before = r.asked.length;
      await m.sync();
      expect(m.clockQuestion, isNotNull);
      expect(r.asked.skip(before), isNot(contains(Cmd.setTime)));
      expect(r.asked.skip(before), isNot(contains(Cmd.logRead)), reason: 'nothing is fetched with a doubtful date');
      expect((m.store.settings['next'], m.store.minutes.length), (200 + day, 200 + day));
      await m.phoneIsRight();
      expect(m.clockQuestion, isNull);
      right(m, r, Iterable.generate(260 + day));
      expect((m.undated, m.lost), (0, 0));
      r.live(10);
      await m.sync();
      right(m, r, Iterable.generate(270 + day));
    });
    test('phone ahead for a while with a band that knows better: nothing happens until it is put right', () async {
      final r = FakeBand(noon)..live(100), m = await model(r);
      await pair(m, r);
      phoneOff = 30 * 86400;
      r.live(day);
      await m.sync();
      expect(m.clockQuestion!.other, closeTo(r.now, 2));
      phoneOff = 0;
      r.live(1);
      await m.sync();
      expect(m.clockQuestion, isNull);
      right(m, r, Iterable.generate(101 + day));
      expect(r.off, 0);
    });
    test('phone behind at the first sync', () async {
      phoneOff = -5 * 86400;
      final r = FakeBand(noon)..live(day), m = await model(r);
      await pair(m, r);
      phoneOff = 0;
      r.live(30);
      await m.sync();
      expect(m.clockQuestion, isNotNull);
      await m.phoneIsRight();
      right(m, r, Iterable.generate(day + 30));
      expect((m.undated, m.lost), (0, 0));
    });
    test('phone behind, and the band was told the right time by another phone', () async {
      phoneOff = -5 * 86400;
      final r = FakeBand(noon)
        ..off = 0
        ..live(day);
      final m = await model(r);
      await pair(m, r);
      expect((m.clockQuestion?.fromBand, m.store.minutes.length, r.off), (true, 0, 0));
      phoneOff = 0;
      await m.sync();
      expect(m.clockQuestion, isNull);
      right(m, r, Iterable.generate(day));
    });
    test('wrong phone, then the band restarts: the minutes from the wrong time are set aside and said, the new ones all come', () async {
      phoneOff = 30 * 86400;
      final r = FakeBand(noon)..live(100), m = await model(r);
      await pair(m, r);
      phoneOff = 0;
      r
        ..restart()
        ..live(500);
      await m.sync();
      expect((m.clockQuestion?.fromBand, m.store.minutes.length), (false, 100));
      await m.phoneIsRight();
      right(m, r, Iterable.generate(500, (i) => 100 + i));
      expect(m.undated, 100);
      expect(File('${home.path}/a/undated.bin').lengthSync(), 100 * LogRecord.size);
    });
    test('a few minutes off is not worth a question', () async {
      final r = FakeBand(noon)..live(100), m = await model(r);
      await pair(m, r);
      phoneOff = -400;
      r.live(100);
      await m.sync();
      expect(m.clockQuestion, isNull);
      r.live(100);
      await m.sync();
      expect({for (final x in m.store.minutes) x.index}, {for (var i = 0; i < 300; i++) i}, reason: 'also the minutes in which the clock went back');
      expect(m.undated, 0);
      final d = m.today;
      expect(d.minutes.length, inInclusiveRange(292, 295), reason: 'five hours of clock time, less the 400 seconds that came twice');
    });
  });

  test('3 "Delete everything" at any moment of a connection stays deleted', () async {
    var commands = 0;
    final all = FakeBand(noon)..live(300), first = await model(all);
    await pair(first, all);
    commands = all.asked.length;
    await first.shut();
    expect(commands, greaterThan(5));
    for (var k = 0; k <= commands; k++) {
      if (home.existsSync()) home.deleteSync(recursive: true);
      final r = FakeBand(noon)..live(300), m = await model(r);
      await m.store.set({'band': 'x'});
      Future<void>? gone;
      if (k == 0) {
        r.gate = Completer();
        m.start();
        await ms(5);
        await (gone = m.deleteEverything());
        r.gate!.complete(); // the band answers after everything is gone
      } else {
        var n = 0;
        r.onCommand = (_) {
          if (++n == k) gone = m.deleteEverything();
        };
        m.start();
        await until(() => gone != null);
      }
      await gone;
      await ms(30);
      await m.store.idle;
      expect((m.hasBand, m.store.minutes.length, m.link, r.up), (false, 0, LinkState.none, null), reason: 'at command $k');
      expect(home.listSync(recursive: true).whereType<File>(), isEmpty, reason: 'at command $k');
    }
  });

  group('4 the screen', () {
    test('stays on during a reading and a long download, and only then', () async {
      final screen = <bool>[], r = FakeBand(noon)..live(3 * day);
      final m = await model(r, awake: screen.add);
      await pair(m, r);
      expect(screen, [true, false], reason: 'the first download');
      r.live(10);
      await m.sync();
      expect(screen.length, 2);
      await m.startEcg(handsOff: Duration.zero);
      expect(screen, [true, false, true]);
      await m.stopEcg();
      expect(screen.last, isFalse);
      unawaited(m.startOxygen());
      expect(screen.last, isTrue);
      await m.stopOxygen();
      expect(screen.last, isFalse);
    });
    test('leaving the app ends a reading and says so', () async {
      final r = FakeBand(noon)..live(3), m = await model(r);
      await pair(m, r);
      await m.startEcg(handsOff: Duration.zero);
      r.event(Evt.ecgState, [EcgState.recording]);
      r.ecg(0);
      await until(() => m.ecg.isNotEmpty);
      m.away(true);
      await ms(20);
      m.away(false);
      expect((m.ecgStep, m.ecgTitle, m.store.ecgs.length), (EcgStep.problem, 'The recording was ended', 0));
      expect(m.ecgText, contains('You left the app or the screen went dark'));
      expect(r.asked, contains(Cmd.ecgStop));
      await m.startOxygen();
      m.away(true);
      await ms(20);
      expect((m.oxygenStep, m.oxygenTitle), (OxygenStep.problem, 'The reading was ended'));
    });
  });

  group('5 an ECG with lost blocks', () {
    Future<EcgRecording> record(bool Function(int block) lost, {bool lastWord = true, bool firstWord = true}) async {
      final r = FakeBand(noon)..live(3), m = await model(r, limit: Duration(milliseconds: lastWord ? 30000 : 300));
      await pair(m, r);
      await m.startEcg(handsOff: Duration.zero);
      r.event(Evt.ecgState, [EcgState.recording], lost: !firstWord);
      for (var i = 0; i < 234; i++) {
        r.ecg(i, lost: lost(i));
      }
      if (lastWord) r.event(Evt.ecgState, [EcgState.finished]);
      await until(() => m.ecgStep == EcgStep.done);
      await m.store.idle;
      final again = Store(m.store.folder);
      await again.load();
      expect(again.ecgs.single.microvolts, m.ecgSaved!.microvolts, reason: 'the file keeps the gaps');
      return m.ecgSaved!;
    }

    test('keeps its length, its beats and its gaps', () async {
      final e = await record((i) => i % 12 == 5);
      expect(e.microvolts.length, 234 * 32);
      expect(e.lost, closeTo(20 * .128, .001));
      expect(e.bpm, 60);
      final beats = [
        for (var i = 0; i < e.microvolts.length; i++)
          if (e.microvolts[i] == 1000) i,
      ];
      expect(beats.every((b) => b % 250 == 5), isTrue, reason: 'every beat is where it was');
      expect(e.shown.indexed.where((v) => v.$2 == null).map((v) => v.$1), e.microvolts.indexed.where((v) => v.$2 == null).map((v) => v.$1));
      expect(ecgQuality(e), allOf(startsWith('Saved with gaps: 2.6 s did not reach the phone.'), isNot(contains('clear signal'))));
      final csv = ecgCsv(e).split('\n');
      expect(csv.length, 234 * 32 + 2);
      expect(csv[1 + 5 * 32], startsWith('0.640,,,'));
      final pdf = latin1.decode(ecgPdf(e));
      expect(pdf, contains('GAPS: 2.6 s of this recording did not reach the phone'));
    });
    test('the page leaves the gap open: no line is drawn across it', () {
      EcgRecording of(bool Function(int i) lost) =>
          EcgRecording(time: noon, bpm: null, simulated: false, microvolts: [for (var i = 0; i < 7500; i++) lost(i) ? null : (900 * math.sin(i / 20)).round()]);
      int starts(EcgRecording e) => RegExp(r'[\d.]+ [\d.]+ m ').allMatches(latin1.decode(ecgPdf(e))).length;
      expect(starts(of((i) => i >= 1000 && i < 1064)) - starts(of((_) => false)), 1);
    });
    test('blocks lost at the end, and before the first word', () async {
      expect((await record((i) => i >= 230)).microvolts.length, 234 * 32);
      expect((await record((_) => false, firstWord: false)).microvolts.length, 234 * 32);
      final e = await record((_) => false, lastWord: false);
      expect((e.microvolts.length, e.lost), (234 * 32, 0.0));
      expect(ecgQuality(e), 'Saved with a clear signal.');
    });
  });

  group('8 errors and silence', () {
    test('whatever the Bluetooth library throws, no screen hangs and nothing escapes', () async {
      final r = FakeBand(noon)..live(3), m = await model(r);
      await pair(m, r);
      r.onCommand = (_) => throw Exception('GATT write failed');
      await m.startOxygen();
      expect((m.oxygenStep, m.oxygenTitle), (OxygenStep.problem, 'The band is out of reach'));
      await m.startEcg(handsOff: Duration.zero);
      expect((m.ecgStep, m.ecgTitle), (EcgStep.problem, 'The band is out of reach'));
      await m.stopEcg();
      await m.stopOxygen();
      await m.setAlarm(on: true);
      await m.stopAlarm();
      await m.refresh();
      await m.sync();
      await m.find((_) {});
      expect((m.syncing, m.alarmOnBand), (null, false));
      m.setLive(true);
      m.setLive(false);
      await ms(20);
    });
    test('a band that goes silent ends a reading after the limit', () async {
      final r = FakeBand(noon)..live(3), m = await model(r, limit: const Duration(milliseconds: 120));
      await pair(m, r);
      await m.startOxygen();
      await until(() => m.oxygenStep == OxygenStep.problem);
      expect(m.oxygenTitle, 'The band stopped answering');
      await m.startEcg(handsOff: Duration.zero);
      r.event(Evt.ecgState, [EcgState.recording]);
      r.ecg(0);
      await until(() => m.ecgStep == EcgStep.problem);
      expect((m.ecgTitle, m.store.ecgs.length), ('The band stopped answering', 0));
    });
    test('a connection that fails in the library is tried again', () async {
      final r = FakeBand(noon)
        ..live(3)
        ..linkError = Exception('133');
      final m = await model(r);
      await m.store.set({'band': 'x'});
      m.start();
      await until(() => m.link == LinkState.waiting);
      r.linkError = null;
      await until(() => m.link == LinkState.connected);
    });
    test('stopped and started again at once: what is left of the first reading does not touch the second', () async {
      final r = FakeBand(noon)..live(3), m = await model(r);
      await pair(m, r);
      final slow = r.late[Cmd.ecgStart] = Completer();
      final one = m.startEcg(handsOff: Duration.zero);
      await until(() => r.asked.contains(Cmd.ecgStart));
      await m.stopEcg();
      await m.startEcg(handsOff: Duration.zero);
      expect(m.ecgStep, EcgStep.touch);
      final from = r.asked.length;
      slow.complete(); // the answer to the first start comes only now
      await one;
      expect(r.asked.skip(from), isEmpty);
      expect(m.ecgStep, EcgStep.touch);
      await m.stopEcg();

      final lost = r.late[Cmd.spo2Start] = Completer();
      final first = m.startOxygen();
      await until(() => r.asked.contains(Cmd.spo2Start));
      await m.stopOxygen();
      await m.startOxygen();
      lost.completeError(Exception('GATT 133'));
      await first;
      expect(m.oxygenStep, OxygenStep.measuring);
    });
    test('the band lost during a reading', () async {
      final r = FakeBand(noon)..live(3), m = await model(r);
      await pair(m, r);
      await m.startEcg(handsOff: Duration.zero);
      r.lose();
      await until(() => m.ecgStep == EcgStep.problem);
      await until(() => m.link == LinkState.connected);
    });
  });

  group('9 days and nights on a journey', () {
    // twelve days at home in New York (UTC-5), asleep from 22:50 to 07:00
    const home5 = -300;
    final from = DateTime.utc(2026, 1, 5, 5).millisecondsSinceEpoch ~/ 1000;
    List<LogRecord> days(int n) => [
      for (var i = 0; i < n * day; i++)
        LogRecord(
          index: i,
          time: from + 60 * i,
          hrX10: i % day < 420 || i % day >= 1370 ? 550 : 750,
          rmssdMs: 45,
          tempC100: 3300,
          steps: 0,
          confidence: 90,
          flags: Flag.worn | (i % day < 420 || i % day >= 1370 ? Flag.asleep : 0),
        ),
    ];
    List<int?> nights(History h) => [for (var d = 7; d < 13; d++) h.dayView(DateTime(2026, 1, d)).night?.night.asleep];

    test('nights stay as they were after a flight to India', () async {
      final log = days(12), s = Store(Directory('${home.path}/s'), zone: (_) => home5);
      await s.load();
      await s.add(log.sublist(0, 10 * day), now: log.last.time);
      final before = nights(History(s.minutes, const Goals(), zone: s.zoneAt));
      expect(before.take(4), everyElement(495), reason: '22:50 to 07:00, and the five still minutes before');
      final t = Store(Directory('${home.path}/s'), zone: (_) => 330);
      await t.load();
      await t.add(log.sublist(10 * day), now: log.last.time);
      expect((t.zoneAt(log[0].time), t.zoneAt(log[10 * day - 1].time), t.zoneAt(log[10 * day].time)), (home5, home5, 330));
      expect(nights(History(t.minutes, const Goals(), zone: t.zoneAt)).take(4), before.take(4));
      final h = History(t.minutes, const Goals(), zone: t.zoneAt).dayView(DateTime(2026, 1, 8));
      expect((h.night!.at(h.night!.night.start).hour, h.night!.at(h.night!.night.start).minute), (22, 45));
    });
    test('a file from before the zone was kept still opens, and then holds on to its zone', () async {
      final d = Directory('${home.path}/s')..createSync(recursive: true);
      File('${d.path}/minutes.bin').writeAsBytesSync([for (final r in days(3)) ...r.pack()]);
      final s = Store(d, zone: (_) => home5);
      await s.load();
      expect((s.minutes.length, s.zoneAt(from)), (3 * day, home5));
      final t = Store(d, zone: (_) => 330);
      await t.load();
      expect((t.minutes.length, t.zoneAt(from)), (3 * day, home5));
    });
    test('an ECG keeps the time on the clock where it was taken', () {
      final e = EcgRecording(time: from, zone: home5, bpm: null, simulated: false, microvolts: List.filled(600, 0));
      expect((e.when.hour, e.when.day), (0, 5));
    });
  });

  group('the days on which the clocks change', () {
    // New York 2026: 8 March 07:00 UTC an hour forward, 1 November 06:00 UTC an hour back
    final spring = DateTime.utc(2026, 3, 8, 7).millisecondsSinceEpoch ~/ 1000, autumn = DateTime.utc(2026, 11, 1, 6).millisecondsSinceEpoch ~/ 1000;
    int newYork(int t) => t >= spring && t < autumn ? -240 : -300;
    History week(int change) {
      final from = change - 4 * 86400;
      return History(
        [
          for (var t = from; t < change + 4 * 86400; t += 60)
            LogRecord(
              index: (t - from) ~/ 60,
              time: t,
              hrX10: 600,
              rmssdMs: 40,
              tempC100: 3300,
              steps: 0,
              confidence: 90,
              // asleep from 23:00 to 07:00 by the clock on the wall
              flags: Flag.worn | (wallTime(t, newYork(t)).hour >= 23 || wallTime(t, newYork(t)).hour < 7 ? Flag.asleep : 0),
            ),
        ],
        const Goals(),
        zone: newYork,
      );
    }

    test('have 23 and 25 hours, and a night of 7 and 9 (and the five still minutes before)', () {
      final s = week(spring), a = week(autumn);
      expect([for (var d = 7; d < 10; d++) s.dayView(DateTime(2026, 3, d)).minutes.length], [1440, 1380, 1440]);
      expect([for (var d = 7; d < 10; d++) s.nightOf(DateTime(2026, 3, d))?.night.asleep], [485, 425, 485]);
      expect([a.dayView(DateTime(2026, 10, 31)), a.dayView(DateTime(2026, 11)), a.dayView(DateTime(2026, 11, 2))].map((d) => d.minutes.length), [
        1440,
        1500,
        1440,
      ]);
      expect([a.nightOf(DateTime(2026, 10, 31)), a.nightOf(DateTime(2026, 11)), a.nightOf(DateTime(2026, 11, 2))].map((n) => n?.night.asleep), [485, 545, 485]);
    });
    test('the same through the zone of this computer (run with TZ=America/New_York)', () {
      final h = History([
        for (var t = spring - 86400; t < spring + 2 * 86400; t += 60)
          LogRecord(index: (t - spring + 86400) ~/ 60, time: t, hrX10: 600, rmssdMs: 0, tempC100: 0, steps: 0, confidence: 0, flags: Flag.worn),
      ], const Goals());
      expect(h.dayView(DateTime(2026, 3, 8)).minutes.length, 1380);
    }, skip: phoneZone(spring) - phoneZone(spring - 60) == 60 ? false : 'this computer is not in New York');
  });

  test('10 copies that the share sheet made go away too', () async {
    for (final d in ['export', 'share_plus/abc']) {
      File('${home.path}/$d/LOOP0-minutes.csv')
        ..createSync(recursive: true)
        ..writeAsStringSync('health data');
    }
    final r = FakeBand(noon)..live(3), m = await model(r);
    await pair(m, r);
    await m.deleteEverything();
    expect((Directory('${home.path}/export').existsSync(), Directory('${home.path}/share_plus').existsSync()), (false, false));
  });

  group('11 minutes lost during the download', () {
    test('are asked for again', () async {
      final r = FakeBand(noon)
        ..live(1000)
        ..loses.addAll({500: 1, 501: 1, 999: 2});
      final m = await model(r);
      await pair(m, r);
      right(m, r, Iterable.generate(1000));
      expect(m.lost, 0);
    });
    test('and said when they never come', () async {
      final r = FakeBand(noon)
        ..live(1000)
        ..loses.addAll({500: 99});
      final m = await model(r);
      await pair(m, r);
      expect((m.store.minutes.length, m.lost, m.store.settings['next']), (999, 1, 1000));
      expect(lossWords(m.undated, m.lost), startsWith('1 minute did not reach the app'));
      final f = m.store.folder.path;
      expect(jsonDecode(File('$f/settings.json').readAsStringSync())['lost'], 1, reason: 'said also after the app was closed');
    });
    test('and said when the band had no room left for them', () async {
      final r = FakeBand(noon)..live(100), m = await model(r);
      await pair(m, r);
      r
        ..live(900)
        ..first = 300;
      await m.sync();
      expect((m.lost, m.store.minutes.length), (200, 800));
    });
  });

  test('12 in the background during the pause between two tries: it connects when it comes back', () async {
    final r = FakeBand(noon)..live(3), m = await model(r, retry: const Duration(milliseconds: 200));
    await pair(m, r);
    r.linkError = Exception('133');
    r.lose();
    await until(() => m.link == LinkState.waiting && r.opened == 1);
    await ms(50);
    m.away(true);
    r.linkError = null;
    await ms(20);
    m.away(false);
    await until(() => m.link == LinkState.connected, 3);
    m
      ..away(true)
      ..away(false);
    r.lose();
    await until(() => r.opened == 3 && m.link == LinkState.connected, 3);
  });

  test('two loops never connect at the same time', () async {
    final r = FakeBand(noon)..live(3), m = await model(r);
    await m.store.set({'band': 'x'});
    r.gate = Completer();
    m.start();
    for (var i = 0; i < 5; i++) {
      m
        ..away(true)
        ..away(false)
        ..start();
      await ms(5);
    }
    r.gate!.complete();
    await until(() => m.link == LinkState.connected);
    await ms(100);
    expect(r.opened, 1);
  });

  testWidgets('the Steps page before the first sync says so, and shows no zero', (t) async {
    late AppModel m;
    await t.runAsync(() async => m = await model(FakeBand(noon)));
    await showScreen(t, m, const StepsScreen(), '3d-steps-nothing-yet');
    expect(find.text('Steps show up here after the next sync.'), findsOneWidget);
    expect(find.text('\u2013'), findsOneWidget);
    for (final x in ['0', 'Today by hour', 'Last 7 days']) {
      expect(find.text(x), findsNothing);
    }
  });

  testWidgets('the screens say it: gaps in an ECG, a reading that was ended, minutes that are missing', (t) async {
    final r = FakeBand(noon)..live(3);
    late AppModel m;
    await t.runAsync(() async {
      m = await model(r);
      await pair(m, r);
      await m.setWrist(Wrist.left);
      await m.startEcg(handsOff: Duration.zero);
      r.event(Evt.ecgState, [EcgState.recording]);
      for (var i = 0; i < 234; i++) {
        r.ecg(i, lost: i % 40 == 27 || i == 226);
      }
      await until(() => m.ecg.length > 7300);
    });
    await showScreen(t, m, const EcgScreen(), '6h-ecg-recording-with-a-gap');
    await t.runAsync(() async {
      r.event(Evt.ecgState, [EcgState.finished]);
      await until(() => m.ecgStep == EcgStep.done);
    });
    await showScreen(t, m, const EcgScreen(), '6i-ecg-saved-with-gaps');
    expect(find.textContaining('Saved with gaps'), findsOneWidget);
    expect(find.textContaining('clear signal'), findsNothing);
    if (pictures != null) await t.runAsync(() => File('$pictures/ecg-with-gaps.pdf').writeAsBytes(ecgPdf(m.ecgSaved!)));
    await t.runAsync(() async {
      await m.startEcg(handsOff: Duration.zero);
      m
        ..away(true)
        ..away(false);
      await until(() => m.syncing == null);
    });
    await showScreen(t, m, const EcgScreen(), '6j-ecg-ended-by-leaving');
    expect(find.text('The recording was ended'), findsOneWidget);
    await t.runAsync(() => m.store.set({'undated': 12}));
    await showScreen(t, m, TodayScreen(toBody: () {}, toBand: () {}), '1b-today-missing-minutes');
    expect(find.textContaining('Some minutes from the band are missing'), findsOneWidget);
    shareFiles = (_) async => throw const FileSystemException('no room');
    await showScreen(t, m, const EcgScreen(), 'share');
    m.ecgStep = EcgStep.done;
    m.changed();
    await t.pump();
    await tap(t, find.text('Share'));
    await tap(t, find.text('Page to print or share (PDF)'));
    expect(find.text("That didn't work"), findsOneWidget);
    await t.pumpWidget(const SizedBox());
  });
}
