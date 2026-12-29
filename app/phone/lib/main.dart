import 'dart:async';
import 'dart:io';

import 'package:flutter/foundation.dart';
import 'package:material_ui/material_ui.dart';
import 'package:flutter/services.dart';
import 'package:path_provider/path_provider.dart';

import 'model/app_model.dart';
import 'model/exports.dart';
import 'model/ble_radio.dart';
import 'model/bridge_radio.dart';
import 'model/demo_radio.dart';
import 'model/radio.dart';
import 'model/store.dart';
import 'screens/body.dart';
import 'screens/band.dart';
import 'screens/ecg.dart';
import 'screens/pair.dart';
import 'screens/today.dart';
import 'theme.dart';
import 'widgets.dart';

/// host:port of the firmware simulator on a computer. Only for development, see README.
const _bridge = String.fromEnvironment('LOOP0_BRIDGE');

Future<void> main() async {
  WidgetsFlutterBinding.ensureInitialized();
  LicenseRegistry.addLicense(() async* {
    for (final f in ['RedHatDisplay', 'RedHatText']) {
      yield LicenseEntryWithLineBreaks([f], await rootBundle.loadString('fonts/$f-OFL.txt'));
    }
  });
  await SystemChrome.setPreferredOrientations([DeviceOrientation.portraitUp]);
  await clearExports();
  final home = await getApplicationSupportDirectory();
  runApp(LoopApp(home: home, radio: _bridge.isEmpty ? BleRadio() : const BridgeRadio(_bridge)));
}

class LoopApp extends StatefulWidget {
  const LoopApp({super.key, required this.home, required this.radio, this.demoRadio, this.clock});
  final Directory home;
  final BandRadio radio;
  final BandRadio Function()? demoRadio;
  final DateTime Function()? clock;
  @override
  State<LoopApp> createState() => _LoopAppState();
}

class _LoopAppState extends State<LoopApp> with WidgetsBindingObserver {
  AppModel? _model;
  final _navigator = GlobalKey<NavigatorState>();

  Directory _folder(bool demo) => Directory('${widget.home.path}/${demo ? 'demo' : 'band'}');

  @override
  void initState() {
    super.initState();
    WidgetsBinding.instance.addObserver(this);
    unawaited(() async {
      await _load(File('${_folder(true).path}/settings.json').existsSync());
    }());
  }

  @override
  void dispose() {
    WidgetsBinding.instance.removeObserver(this);
    _model?.dispose();
    super.dispose();
  }

  @override
  void didChangeAppLifecycleState(AppLifecycleState state) {
    if (state == AppLifecycleState.paused) _model?.away(true);
    if (state == AppLifecycleState.resumed) _model?.away(false);
  }

  Future<void> _load(bool demo) async {
    final store = Store(_folder(demo));
    await store.load();
    final given = demo ? widget.demoRadio?.call() : null;
    if (given != null && store.settings['band'] == null) await store.set({'band': 'demo', 'alarms': DemoRadio.alarms});
    final radio = given ?? (demo ? await DemoRadio.of(store, clock: widget.clock) : widget.radio);
    if (radio is DemoRadio) radio.rightWrist = () => store.settings['wrist'] == Wrist.right.name;
    final m = AppModel(radio: radio, store: store, clock: widget.clock, demo: demo, onSwitch: (d) => unawaited(_switch(d)));
    if (!mounted) return m.dispose();
    setState(() => _model = m);
    m.start();
  }

  Future<void> _switch(bool demo) async {
    final old = _model;
    if (old == null || old.demo == demo) return;
    _navigator.currentState?.popUntil((r) => r.isFirst);
    setState(() => _model = null);
    // the screens still hold the old model during this frame
    await WidgetsBinding.instance.endOfFrame;
    await old.shut();
    old.dispose();
    if (!demo && _folder(true).existsSync()) await _folder(true).delete(recursive: true);
    await _load(demo);
  }

  @override
  Widget build(BuildContext context) => AnnotatedRegion<SystemUiOverlayStyle>(
    value: SystemUiOverlayStyle.dark.copyWith(statusBarColor: Colors.transparent, systemNavigationBarColor: Tone.white),
    child: MaterialApp(
      title: 'LOOP\u00D8',
      debugShowCheckedModeBanner: false,
      theme: appTheme(),
      navigatorKey: _navigator,
      builder: (context, child) {
        final m = _model, page = child ?? const SizedBox();
        return ColoredBox(
          color: Tone.ground,
          child: Center(
            child: ConstrainedBox(
              constraints: const BoxConstraints(maxWidth: Gap.widest),
              child: m == null ? const SizedBox.expand() : AppScope(model: m, child: page),
            ),
          ),
        );
      },
      home: const Home(),
    ),
  );
}

/// The first connection until there is a band, then the four tabs.
class Home extends StatefulWidget {
  const Home({super.key});
  @override
  State<Home> createState() => _HomeState();
}

class _HomeState extends State<Home> {
  bool? _inside;
  int _tab = 0;

  void _open(int tab) {
    final m = AppScope.read(context);
    setState(() => _tab = tab);
    m.setLive(tab == 1);
    if (tab != 2 && (m.ecgStep == EcgStep.check || m.ecgStep == EcgStep.touch || m.ecgStep == EcgStep.recording)) unawaited(m.stopEcg());
  }

  @override
  Widget build(BuildContext context) {
    final m = AppScope.of(context);
    if (!m.hasBand) _inside = false;
    _inside ??= m.hasBand;
    if (!_inside!) {
      return PairScreen(
        onDone: () => setState(() {
          _inside = true;
          _tab = 0;
        }),
      );
    }
    assert(_Tabs._tabs.length == 4, 'the tab switch below and _Tabs._tabs must stay in lockstep');
    return Scaffold(
      body: Column(
        children: [
          Expanded(
            child: switch (_tab) {
              0 => TodayScreen(toBody: () => _open(1), toBand: () => _open(3)),
              1 => const BodyScreen(),
              2 => const EcgScreen(),
              _ => const BandScreen(),
            },
          ),
          if (m.alarmRings) Side(top: 12, bottom: 12, child: BigButton('Stop the wake-up buzz', onTap: m.stopAlarm)),
          _Tabs(tab: _tab, onTap: _open),
        ],
      ),
    );
  }
}

class _Tabs extends StatelessWidget {
  const _Tabs({required this.tab, required this.onTap});
  final int tab;
  final ValueChanged<int> onTap;
  static const _tabs = [('Today', IconPaths.today), ('Body', IconPaths.body), ('ECG', IconPaths.ecg), ('Band', IconPaths.band)];
  @override
  Widget build(BuildContext context) {
    final bottom = MediaQuery.paddingOf(context).bottom;
    return Container(
      height: Gap.nav + (bottom > Gap.navPad ? bottom : Gap.navPad),
      padding: EdgeInsets.fromLTRB(12, 0, 12, bottom > Gap.navPad ? bottom : Gap.navPad),
      decoration: const BoxDecoration(
        color: Tone.white,
        border: Border(top: BorderSide(color: Tone.line)),
      ),
      child: Row(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          for (final (i, (name, icon)) in _tabs.indexed)
            Expanded(
              child: Tap(
                label: name,
                selected: i == tab,
                onTap: () => onTap(i),
                child: Column(
                  mainAxisAlignment: MainAxisAlignment.center,
                  children: [
                    LineIcon(icon, weight: i == tab ? 2.1 : 1.7, color: i == tab ? Tone.text : Tone.soft),
                    const SizedBox(height: 3),
                    Text(
                      name,
                      style: Type.body(13, 16, weight: i == tab ? 600 : 500, color: i == tab ? Tone.text : Tone.soft),
                      textScaler: MediaQuery.textScalerOf(context).clamp(maxScaleFactor: 1.2),
                    ),
                  ],
                ),
              ),
            ),
        ],
      ),
    );
  }
}
