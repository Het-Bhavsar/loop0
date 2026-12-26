import 'dart:io';
import 'dart:typed_data';
import 'dart:ui' as ui;

import 'package:flutter/material.dart';
import 'package:flutter/rendering.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:loop0_app/main.dart';
import 'package:loop0_app/model/app_model.dart';
import 'package:loop0_app/model/demo_radio.dart';
import 'package:loop0_app/model/radio.dart';
import 'package:loop0_app/theme.dart';
import 'package:loop0_app/widgets.dart';

/// Walks through the whole app with the made-up band. LOOP0_PICTURES=folder also saves every screen as a picture.
final String? pictures = Platform.environment['LOOP0_PICTURES'];

class NoRadio implements BandRadio {
  NoRadio(this.state);
  RadioState state;
  @override
  Future<RadioState> prepare() async => state;
  @override
  Stream<FoundBand> search() => const Stream.empty();
  @override
  BandLink band(String id) => throw StateError('no band');
}

late Directory home;

Future<void> wait(WidgetTester t, [int ms = 60]) async {
  await t.pump(Duration(milliseconds: ms));
  await t.pump();
}

Future<void> until(WidgetTester t, bool Function() ok, [int seconds = 60]) async {
  final w = Stopwatch()..start();
  while (!ok()) {
    if (w.elapsed.inSeconds > seconds) {
      fail('waited $seconds s. On screen: ${t.allWidgets.whereType<Text>().map((x) => x.data).nonNulls.take(12).join(' | ')}');
    }
    await wait(t);
  }
}

Future<void> see(WidgetTester t, String text) => until(t, () => find.text(text).evaluate().isNotEmpty);

Future<void> picture(WidgetTester t, String name) async {
  await wait(t, 350);
  expect(t.takeException(), isNull);
  if (pictures == null) return;
  final box = t.renderObject<RenderRepaintBoundary>(find.byKey(const ValueKey('all')));
  final image = await box.toImage(pixelRatio: 2);
  final png = await image.toByteData(format: ui.ImageByteFormat.png);
  File('$pictures/$name.png').writeAsBytesSync(Uint8List.sublistView(png!));
}

Future<void> start(
  WidgetTester t, {
  BandRadio? radio,
  DemoRadio Function()? demo,
  Size size = const Size(390, 844),
  EdgeInsets inset = EdgeInsets.zero,
  double text = 1,
}) async {
  t.view.physicalSize = size * 2;
  t.view.devicePixelRatio = 2;
  t.view.padding = FakeViewPadding(top: inset.top * 2, bottom: inset.bottom * 2);
  t.platformDispatcher.textScaleFactorTestValue = text;
  addTearDown(t.view.reset);
  addTearDown(t.platformDispatcher.clearAllTestValues);
  home = Directory.systemTemp.createTempSync('loop0_screens');
  await t.binding.setSurfaceSize(size);
  addTearDown(() => t.binding.setSurfaceSize(null));
  final began = DateTime.now();
  DateTime clock() => DateTime(2026, 12, 23, 18, 40).add(DateTime.now().difference(began));
  await t.pumpWidget(
    RepaintBoundary(
      key: const ValueKey('all'),
      child: LoopApp(
        home: home,
        radio: radio ?? DemoRadio(clock: clock, speed: 10),
        demoRadio: demo ?? () => DemoRadio(clock: clock, speed: 10),
        clock: clock,
      ),
    ),
  );
  await t.runAsync(() => precacheImage(const AssetImage('assets/band.webp'), t.element(find.byType(LoopApp))));
  await wait(t, 200);
}

Future<void> tap(WidgetTester t, Finder f) async {
  await t.ensureVisible(f);
  await t.tap(f);
  await wait(t, 400);
}

AppModel model(WidgetTester t) => AppScope.read(t.element(find.byType(Home, skipOffstage: false)));

/// Opens every screen on a phone of this size. Text that runs over an edge makes Flutter throw, and the test fail.
void everyScreen(String name, Size size, EdgeInsets inset, [double text = 1]) {
  testWidgets('$name: nothing runs over an edge', (t) async {
    await start(t, size: size, inset: inset, text: text);
    final n = name.replaceAll(' ', '-');
    await picture(t, '$n-0');
    await tap(t, find.text('No band yet? Look around with a made-up one'));
    await until(t, () => find.byType(Home).evaluate().isNotEmpty && model(t).syncedAt != null && model(t).syncing == null);
    await picture(t, '$n-1');
    titleIsClear(t);
    for (final (i, s) in ['Ready', 'Effort', 'Steps', 'Sleep'].indexed) {
      await tap(t, find.text(s));
      await picture(t, '$n-${i + 2}');
      await tap(t, find.bySemanticsLabel('Close'));
    }
    for (final (i, s) in ['Body', 'ECG', 'Band'].indexed) {
      await tap(t, find.bySemanticsLabel(s));
      await picture(t, '$n-${i + 6}');
      if (s == 'Body') {
        await tap(t, find.text('Blood oxygen'));
        await picture(t, '$n-oxygen');
        await tap(t, find.text('Measure'));
        await picture(t, '$n-oxygen-busy');
        await tap(t, find.bySemanticsLabel('Close'));
        expect(model(t).oxygenStep, OxygenStep.ready, reason: 'closing the screen stops the reading');
      }
      if (s == 'Band') titleIsClear(t);
      if (s == 'ECG') {
        final button = t.getRect(find.widgetWithText(BigButton, 'Start 30 seconds')), tabs = t.getRect(find.bySemanticsLabel('Body'));
        expect(button.bottom, lessThanOrEqualTo(tabs.top), reason: 'the start button is in sight without scrolling');
      }
    }
  });
}

/// The lines above the band picture don't run over the dark band.
void titleIsClear(WidgetTester t) {
  final words = t.getRect(find.descendant(of: find.byType(Header), matching: find.byType(Text)).at(1)), band = t.getRect(find.byType(Image).first);
  expect(words.bottom, lessThanOrEqualTo(band.top + 16), reason: 'the corner where the band starts is lower than the top of its picture');
}

/// One screen by itself, with a model the test has made. LOOP0_PICTURES saves it too.
Future<void> showScreen(WidgetTester t, AppModel m, Widget screen, String name) async {
  t.view.physicalSize = const Size(780, 1688);
  t.view.devicePixelRatio = 2;
  addTearDown(t.view.reset);
  await t.binding.setSurfaceSize(const Size(390, 844));
  addTearDown(() => t.binding.setSurfaceSize(null));
  await t.pumpWidget(
    RepaintBoundary(
      key: const ValueKey('all'),
      child: MaterialApp(
        debugShowCheckedModeBanner: false,
        theme: appTheme(),
        builder: (_, c) => AppScope(model: m, child: c!),
        home: Scaffold(key: ValueKey(name), body: screen),
      ),
    ),
  );
  await t.runAsync(() async {
    await precacheImage(const AssetImage('assets/band.webp'), t.element(find.byType(Scaffold).first));
    while (m.update.looking) {
      await Future<void>.delayed(const Duration(milliseconds: 2));
    }
  });
  await wait(t, 400);
  await wait(t, 400);
  expect(t.takeException(), isNull);
  await t.runAsync(() => save(t, name));
}

Future<void> save(WidgetTester t, String name) async {
  if (pictures == null) return;
  final image = await t.renderObject<RenderRepaintBoundary>(find.byKey(const ValueKey('all'))).toImage(pixelRatio: 2);
  File('$pictures/$name.png').writeAsBytesSync(Uint8List.sublistView((await image.toByteData(format: ui.ImageByteFormat.png))!));
}
