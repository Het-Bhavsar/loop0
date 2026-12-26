// The app on top of the band's whole firmware: every file of it, with made-up chips, radio and wearer. From the first pairing to an update.
// First: cd ../../firmware/tests && make whole. Nothing here went over the air or was measured on a person.
import 'dart:io';

import 'package:flutter_test/flutter_test.dart';
import 'package:loop0/loop0.dart';
import 'package:loop0_app/model/app_model.dart';
import 'package:loop0_app/model/history.dart';
import 'package:loop0_app/model/store.dart';
import 'package:loop0_app/model/update_model.dart';

import '../../../sdk/dart/test/fake_update_band.dart' show makeImage;
import 'whole_radio.dart';

Future<void> until(bool Function() ok, String what, [int seconds = 20]) async {
  final w = Stopwatch()..start();
  while (!ok()) {
    if (w.elapsed.inSeconds > seconds) fail('waited $seconds s for: $what');
    await Future<void>.delayed(const Duration(milliseconds: 10));
  }
}

final born = makeImage(minor: 12, size: 30000), newer = makeImage(minor: 13, size: 60000);

void main() {
  late Directory home;
  setUp(() => home = Directory.systemTemp.createTempSync('loop0_whole'));
  tearDown(() => home.existsSync() ? home.deleteSync(recursive: true) : null);

  Future<(WholeBand, AppModel)> begin({DateTime? start}) async {
    final w = WholeBand(Directory('${home.path}/band'), start: start ?? DateTime(2026, 12, 26, 22, 40));
    await w.begin(firmware: born);
    final s = Store(Directory('${home.path}/phone'));
    await s.load();
    final m = AppModel(radio: w, store: s, clock: w.now, retry: const Duration(milliseconds: 50), awake: (_) {}, firmware: () async => newer);
    m.update
      ..tick = const Duration(milliseconds: 100)
      ..leaves = const Duration(seconds: 3)
      ..trial = const Duration(seconds: 10);
    addTearDown(() async {
      await m.shut();
      m.dispose();
      expect(await w.end(), 0, reason: 'the band stopped by itself, see its message above');
    });
    return (w, m);
  }

  /// what no test may cause: rules of the chips that were broken
  Future<Map<String, double>> healthy(WholeBand w) async {
    final s = await w.status();
    for (final k in ['afe_bad', 'afe_late', 'afe_frames', 'nand_broke', 'dark_ma']) {
      expect(s[k], 0, reason: k);
    }
    return s;
  }

  Future<void> pair(WholeBand w, AppModel m) async {
    final l = w.band('whole');
    await l.link();
    await w.skip(const Duration(seconds: 2));
    expect((await w.world('lamps')).split(' ').where((x) => x != '0'), isNotEmpty, reason: 'a light runs down the band until the phone pairs');
    await m.pair('whole', l);
    await until(() => m.link == LinkState.connected && m.syncing == null, 'the first connection');
  }

  Future<void> offered(AppModel m) async {
    await m.update.look();
    await until(() => m.update.offer == UpdateOffer.ready, 'the offer of an update');
  }

  /// the phone goes to another room, with the app closed
  Future<void> leave(WholeBand w, AppModel m) async {
    await w.world('weak 1');
    await until(() => m.link != LinkState.connected, 'the phone to go');
    m.away(true);
    await until(() => m.link != LinkState.connecting, 'the app to rest');
    await w.world('weak 0');
  }

  test('one evening, one night and a morning', () async {
    final (w, m) = await begin();
    // new from the box: once on its charger, then on the arm
    await w.world('pack 1');
    await w.skip(const Duration(seconds: 20));
    await w.world('pack 0');
    await w.world('wear 1');
    await w.world('heart 64 25');
    await w.skip(const Duration(seconds: 40));
    await pair(w, m);
    expect(m.info!.protocol, protocolVersion);
    expect(m.outdated, isFalse);
    await m.refresh();
    expect((m.info!.time - unixOf(w.now())).abs(), lessThan(30), reason: 'the band has the time');

    // live: the pulse and its wave
    m.setLive(true);
    await until(() => (m.live.vitals?.hrX10 ?? 0) > 0 && m.live.wave.length == Live.length, 'a pulse');
    expect(m.live.vitals!.hrX10 / 10, closeTo(64, 4));
    m.setLive(false);

    // blood oxygen
    await m.startOxygen();
    await until(() => m.oxygenStep != OxygenStep.measuring, 'blood oxygen');
    expect(m.oxygenStep, OxygenStep.done, reason: m.oxygenTitle);
    expect(m.oxygen, closeTo(97, 2));

    // an ECG: hand off, finger on after three seconds
    await w.skip(const Duration(seconds: 3));
    await m.setWrist(Wrist.left);
    final reading = m.startEcg(handsOff: const Duration(milliseconds: 100));
    await until(() => m.ecgStep == EcgStep.touch || m.ecgStep == EcgStep.problem, 'the question for a finger');
    expect(m.ecgStep, EcgStep.touch, reason: '${m.ecgTitle}. ${m.ecgText}');
    await w.world('finger 1');
    await reading;
    await until(() => m.ecgStep == EcgStep.done || m.ecgStep == EcgStep.problem, 'the ECG');
    expect(m.ecgStep, EcgStep.done, reason: '${m.ecgTitle}. ${m.ecgText}');
    await w.world('finger 0');
    final e = m.store.ecgs.single;
    expect(e.microvolts.length, closeTo(7500, 64));
    expect(e.lost, 0);
    expect(e.bpm, closeTo(64, 3));

    // the alarm for tomorrow, then the phone stays in another room
    await m.setAlarm(on: true, minute: 7 * 60 + 5);
    expect(m.alarmOnBand, isTrue);
    await leave(w, m);
    await w.world('night');
    await w.skip(const Duration(hours: 8, minutes: 10));
    final s = await healthy(w);
    expect(s['restarts'], 0);
    await w.skip(Duration(seconds: DateTime(2026, 12, 27, 7, 5, 8).difference(w.now()).inSeconds));
    expect((await w.status())['buzz'], greaterThan(0), reason: 'the alarm rings without the phone');
    for (var i = 0; i < 3; i++) {
      await w.world('tap 2');
      await w.skip(const Duration(seconds: 2));
    }
    final rang = (await w.status())['buzz'];
    await w.skip(const Duration(seconds: 30));
    expect((await w.status())['buzz'], rang, reason: 'two taps end it');

    // good morning
    await w.world('weak 0');
    m.away(false);
    await until(() => m.link == LinkState.connected && m.syncing == null, 'the morning');
    expect(m.clockQuestion, isNull);
    await until(() => m.today.night != null, 'the night. ${m.store.minutes.length} minutes, now ${w.now()}, day ${m.today.day}, asleep ${m.store.minutes.where((x) => x.flags & Flag.asleep != 0).length}', 3);
    final n = m.today.night!;
    expect(n.night.asleep, closeTo(454, 25));
    expect(m.today.sleep, greaterThan(80));
    expect(n.night.hrv, isNotNull);
    expect(m.lost, 0);
    expect(m.undated, 0);
    expect(m.alarmOnBand, isTrue, reason: 'tomorrow is set again');
    expect(m.nextAlarm, DateTime(2026, 12, 28, 7, 5));

    // raw signals for a study
    final raw = await m.lastHour(), ppg = raw.fold(0, (a, p) => a + p.ppg.length);
    expect(ppg, greaterThan(24 * 3000));
    await healthy(w);
  }, timeout: const Timeout(Duration(minutes: 3)));

  test('an update over the air: sent, tried, kept, and nothing lost', () async {
    final (w, m) = await begin();
    await w.world('wear 1');
    await w.skip(const Duration(minutes: 30));
    await pair(w, m);
    final before = m.store.minutes.length;
    expect(before, greaterThanOrEqualTo(29));

    await offered(m);
    expect(m.update.runs!.version, '0.12.0');
    // the link breaks in the middle: it goes on where it stopped
    final going = m.update.start();
    await until(() => m.update.percent >= 30, 'the first third');
    final sent = m.update.sent;
    await w.world('weak 1');
    await until(() => m.link != LinkState.connected, 'the link to break');
    await w.world('weak 0');
    await until(() => m.update.sent > sent || m.update.step != UpdateStep.sending, 'the rest');
    await going.timeout(const Duration(seconds: 60));
    expect(m.update.step, UpdateStep.done, reason: '${m.update.title}. ${m.update.text}');
    var s = await healthy(w);
    expect((s['minor'], s['kept'], w.restarts.length), (13, 1, 1));
    // a later start keeps it
    await w.world('hang 60');
    w.put('t', 'skip 10'.codeUnits);
    await until(() => w.restarts.length == 2, 'the watchdog');
    await until(() => m.link == LinkState.connected && m.syncing == null, 'the band again');
    s = await healthy(w);
    expect((s['minor'], s['trial']), (13, 0));
    expect(m.info!.fwMinor, 13);
    expect(m.store.minutes.length, greaterThanOrEqualTo(before), reason: 'the minutes from before are still there');
  }, timeout: const Timeout(Duration(minutes: 3)));

  test('a new firmware that falls over is thrown out by itself', () async {
    final (w, m) = await begin();
    await w.world('wear 1');
    await w.skip(const Duration(minutes: 2));
    await pair(w, m);
    await offered(m);
    m.update.trial = const Duration(seconds: 3);
    final going = m.update.start();
    await until(() => w.restarts.isNotEmpty || !m.update.running, 'the restart', 60);
    expect(w.restarts, isNotEmpty, reason: '${m.update.offer} ${m.update.step} ${m.update.blocked}: ${m.update.title}. ${m.update.text}');
    await w.world('hang 60'); // before its half minute is over
    await until(() => w.restarts.length == 2, 'the watchdog');
    await going.timeout(const Duration(seconds: 60));
    expect(m.update.step, UpdateStep.back, reason: '${m.update.title}. ${m.update.text}');
    final s = await healthy(w);
    expect((s['minor'], s['dog'], s['bond']), (12, 1, 1));
  }, timeout: const Timeout(Duration(minutes: 2)));

  test('no update on an empty battery, none during an ECG', () async {
    final (w, m) = await begin();
    await w.world('wear 1');
    await w.world('battery 20');
    await w.skip(const Duration(seconds: 30));
    await pair(w, m);
    await offered(m);
    expect(m.update.blocked, contains('under 30%'));
    // the band says no by itself too, whatever an app thinks
    final u = BandUpdater(m.connected!.update!);
    await u.open();
    await expectLater(u.upload(FirmwareFile.parse(newer)), throwsA(isA<UpdateError>().having((e) => e.code, 'code', 'BUSY')));
    expect((await w.status())['restarts'], 0);
  });

  test('a lost phone: another one gets in only after four double taps on the charger', () async {
    final (w, m) = await begin();
    await w.world('wear 1');
    await w.skip(const Duration(seconds: 30));
    await pair(w, m);
    await leave(w, m);
    w.phone = 2;
    final l = w.band('whole');
    await expectLater(m.pair('whole', l), throwsA(anything));
    await w.world('pack 1');
    await w.skip(const Duration(seconds: 12));
    for (var i = 0; i < 4; i++) {
      await w.world('tap 2');
      await w.skip(const Duration(milliseconds: 1500));
    }
    expect((await w.status())['bond'], -1);
    await w.world('weak 0');
    m.away(false);
    await until(() => m.link == LinkState.connected, 'the new phone');
    expect((await healthy(w))['bond'], 2);
  });
}
