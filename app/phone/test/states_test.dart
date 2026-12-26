import 'dart:ui' show Tristate;
import 'dart:io';

import 'package:flutter_test/flutter_test.dart';
import 'package:loop0_app/model/app_model.dart';
import 'package:loop0_app/main.dart';
import 'package:loop0_app/model/demo_radio.dart';
import 'package:loop0_app/model/radio.dart';

import 'walk.dart';

void main() {
  testWidgets('without hardware: the made-up band, and back', (t) async {
    await start(t, radio: NoRadio(RadioState.off));
    await see(t, 'Connect');
    await tap(t, find.text('Connect'));
    await see(t, 'Turn on Bluetooth');
    await picture(t, '9-bluetooth-off');
    await tap(t, find.text('No band yet? Look around with a made-up one'));
    await until(t, () => find.byType(Home).evaluate().isNotEmpty && model(t).syncedAt != null && model(t).syncing == null);
    expect(find.textContaining('made-up data'), findsOneWidget);
    await tap(t, find.bySemanticsLabel('Band'));
    expect(find.text('This band is part of the app. Everything it sends is made up.'), findsOneWidget);
    await tap(t, find.text('Connect another band'));
    await see(t, 'Hold the band\nnear your phone');
    expect(Directory('${home.path}/demo').existsSync(), isFalse, reason: 'made-up minutes never mix with real ones');
  });

  testWidgets('a band with three nights, on its charger', (t) async {
    late DemoRadio r;
    await start(t, demo: () => r = DemoRadio(clock: () => DateTime(2026, 12, 23, 18, 40), days: 3, charging: true, battery: 21));
    await tap(t, find.text('No band yet? Look around with a made-up one'));
    await until(t, () => find.byType(Home).evaluate().isNotEmpty && model(t).syncedAt != null && model(t).syncing == null);
    expect(find.textContaining('of 8 nights'), findsOneWidget);
    await picture(t, '9b-three-nights');
    await tap(t, find.bySemanticsLabel('Body'));
    await picture(t, '9c-body-charging');
    await tap(t, find.bySemanticsLabel('ECG'));
    expect(find.text('Take the band off charge'), findsOneWidget);
    await picture(t, '9d-ecg-charging');
    r.charging = false;
    await model(t).refresh();
    await wait(t);
    expect(find.text('Take an ECG'), findsOneWidget, reason: 'the screen follows the band');
    r.onSkin = true;
    await tap(t, find.text('Start 30 seconds'));
    await t.tapAt(const Offset(200, 60));
    await wait(t, 600);
    expect((model(t).ecgStep, model(t).wrist), (EcgStep.ready, null), reason: 'no answer, no recording');
    await tap(t, find.text('Which wrist wears the band?'));
    await tap(t, find.text('Left wrist'));
    expect(model(t).ecgStep, EcgStep.ready, reason: 'choosing the wrist does not start a recording');
    expect(find.text('Band on your left wrist'), findsOneWidget);
    await tap(t, find.text('Start 30 seconds'));
    await see(t, 'The metal is touching skin');
    await picture(t, '9e-on-skin');
  });

  testWidgets('touch areas and names for screen readers', (t) async {
    final h = t.ensureSemantics();
    await start(t);
    await tap(t, find.text('No band yet? Look around with a made-up one'));
    await until(t, () => find.byType(Home).evaluate().isNotEmpty && model(t).syncedAt != null && model(t).syncing == null);
    for (final s in ['Today', 'Body', 'ECG', 'Band']) {
      await tap(t, find.bySemanticsLabel(s).last);
      await expectLater(t, meetsGuideline(iOSTapTargetGuideline), reason: s);
      await expectLater(t, meetsGuideline(labeledTapTargetGuideline), reason: s);
    }
    final box = t.getSemantics(find.bySemanticsLabel(RegExp('^Buzz to wake me'))).flagsCollection;
    expect(box.isEnabled, Tristate.isTrue, reason: 'otherwise it is read out as dimmed');
    h.dispose();
  });
}
