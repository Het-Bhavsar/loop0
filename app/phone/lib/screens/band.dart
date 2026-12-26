import 'package:flutter/material.dart';
import 'package:loop0/loop0.dart' show Flag;

import '../model/app_model.dart';
import '../model/history.dart' show at;
import '../model/radio.dart';
import '../model/update_model.dart';
import '../theme.dart';
import '../widgets.dart';
import '../words.dart';
import 'data.dart';
import 'pair.dart';
import 'sleep.dart' show chooseAlarm;
import 'today.dart' show open;
import 'update.dart';

class BandScreen extends StatefulWidget {
  const BandScreen({super.key});
  @override
  State<BandScreen> createState() => _BandScreenState();
}

class _BandScreenState extends State<BandScreen> {
  /// the light that is on while the band buzzes
  int? _light;
  bool _finding = false;

  Future<void> _find(AppModel m) async {
    setState(() => _finding = true);
    await m.find((k) {
      if (mounted) setState(() => _light = k);
    });
    if (mounted) {
      setState(() {
        _finding = false;
        _light = null;
      });
    }
  }

  static String? _trouble(AppModel m) {
    if (m.problem != null) return m.problem;
    if (m.radioState != RadioState.ready) return radioProblem(m.radioState).$2;
    if (m.outdated) return 'This band has older software than the app, so nothing comes in from it. Tap Update below.';
    final f = m.info?.flags ?? 0;
    if (f & Flag.notCharging != 0) return 'The band is on its charger but does not fill. Take the charger off, wipe both sides dry and slide it on again.';
    if (f & Flag.sensorFault != 0) return "The light sensor doesn't answer, so there is no heart rate. Put the band on its charger for a moment.";
    return null;
  }

  @override
  Widget build(BuildContext context) {
    final m = AppScope.of(context), b = m.battery, here = m.link == LinkState.connected, sync = m.syncing, trouble = _trouble(m);
    final drop = Header.extra(context, title: 'Band', sub: linkWords(m), beside: 80);
    return PageBody(
      bottom: false,
      children: [
        Stack(
          children: [
            SizedBox(
              height: BandPicture.height(context, 372, 434 + (trouble == null ? 0 : 80), drop),
              width: double.infinity,
              child: BandPicture(
                drop: drop,
                left: -14,
                top: 88,
                width: 476,
                lights: [for (var i = 0; i < 4; i++) _light != null ? _light == i : (b ?? 0) > i * 25],
                label: 'The band: black knit in a dark frame with four small lights at its end',
              ),
            ),
            Header(
              title: 'Band',
              sub: linkWords(m),
              onPicture: true,
              trailing: Transform.translate(offset: const Offset(5.4, 7), child: const NameMark(height: 14)),
            ),
          ],
        ),
        Side(
          top: 19,
          child: Row(
            crossAxisAlignment: CrossAxisAlignment.end,
            children: [
              Expanded(
                child: Semantics(
                  label: b == null ? 'Battery unknown' : 'Battery $b percent',
                  excludeSemantics: true,
                  child: OneLine(b == null ? '\u2013' : '$b%', Type.number(60, 49, spacing: -2.1)),
                ),
              ),
              const SizedBox(width: 12),
              SizedBox(
                width: 168,
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.stretch,
                  children: [
                    FourBar(b ?? 0),
                    const SizedBox(height: 8),
                    Text(b == null ? 'Battery not known yet' : (m.charging ? 'Charging' : bandLights(b)), style: Type.small),
                  ],
                ),
              ),
            ],
          ),
        ),
        if (trouble != null) Side(top: 18, child: Notice(trouble)),
        if (m.clockQuestion case final q?) _Clocks(q),
        if (lossWords(m.undated, m.lost) case final words?)
          Side(
            top: 18,
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Notice(words),
                TextLink('OK, I have read this', onTap: m.readLosses),
              ],
            ),
          ),
        Side(
          top: 24,
          child: ButtonPair(
            BigButton(
              sync == null
                  ? 'Sync now'
                  : sync.$2 == 0
                  ? 'Syncing'
                  : '${sync.$1} of ${sync.$2} min',
              onTap: here ? m.sync : null,
            ),
            BigButton(
              _finding ? 'Buzzing now' : 'Find my band',
              kind: ButtonKind.second,
              onTap: here && !_finding ? () => _find(m) : (_finding ? () {} : null),
            ),
          ),
        ),
        Side(
          top: 10,
          child: Container(
            constraints: const BoxConstraints(minHeight: Gap.button),
            decoration: const BoxDecoration(
              border: Border(bottom: BorderSide(color: Tone.line)),
            ),
            child: Row(
              children: [
                Expanded(
                  child: Tap(
                    label: 'Wake-up buzz at ${clockMinutes(m.alarmMinute)}. Change the time',
                    onTap: () => chooseAlarm(context),
                    child: ConstrainedBox(
                      constraints: const BoxConstraints(minHeight: Gap.button - 1),
                      child: Column(
                        mainAxisAlignment: MainAxisAlignment.center,
                        crossAxisAlignment: CrossAxisAlignment.start,
                        children: [
                          Text('Buzz to wake me at ${clockMinutes(m.alarmMinute)}', style: Type.body(16, 21)),
                          if (m.alarmOn && !m.alarmOnBand)
                            Text('Not on the band yet. It goes there when connected', style: Type.body(13, 18, color: Tone.soft))
                          else if (m.alarmOn)
                            Text('Tap the band twice to stop it', style: Type.body(13, 18, color: Tone.soft)),
                        ],
                      ),
                    ),
                  ),
                ),
                CheckBoxMark(
                  on: m.alarmOn,
                  label: 'Buzz to wake me at ${clockMinutes(m.alarmMinute)}',
                  onTap: () => m.setAlarm(on: !m.alarmOn),
                ),
              ],
            ),
          ),
        ),
        Side(
          child: ListRow(text: 'Your data', trailing: ListRow.arrow, onTap: () => open(context, const DataScreen())),
        ),
        Side(
          child: ListRow(
            text: 'Update',
            trailing: Row(
              children: [
                if (updateWords(m.update) case final s?) ...[Text(s, style: Type.body(15, 20, color: Tone.soft)), const SizedBox(width: 10)],
                ListRow.arrow,
              ],
            ),
            onTap: () => open(context, const UpdateScreen()),
          ),
        ),
        Side(
          child: ListRow(text: 'Use the band with a new phone', trailing: ListRow.arrow, onTap: () => forgetHelp(context)),
        ),
        Side(
          child: ListRow(
            text: 'Connect another band',
            strong: true,
            below: false,
            trailing: ListRow.arrow,
            onTap: () => m.demo ? m.onSwitch?.call(false) : open(context, PairScreen(onDone: () => Navigator.of(context).pop(), canClose: true)),
          ),
        ),
        if (m.simulated)
          Side(
            bottom: 10,
            child: Text(
              m.demo ? 'This band is part of the app. Everything it sends is made up.' : 'Test firmware: this band is sending made-up signals, not yours.',
              style: Type.body(13, 18, color: Tone.soft),
            ),
          ),
      ],
    );
  }
}

/// One word next to the Update row, or nothing.
String? updateWords(UpdateModel u) => u.running
    ? 'Running'
    : switch (u.offer) {
        UpdateOffer.ready => 'Version ${u.file!.version}',
        UpdateOffer.current => 'Up to date',
        UpdateOffer.trial => 'On trial',
        _ => null,
      };

/// How the band lets go of its phone. It keeps one phone only.
Future<void> forgetHelp(BuildContext context) => sheet<void>(
  context,
  (c) => Column(
    crossAxisAlignment: CrossAxisAlignment.stretch,
    mainAxisSize: MainAxisSize.min,
    children: [
      Text('Make the band forget its phone', style: Type.title),
      const SizedBox(height: 8),
      Text(forgetText, style: Type.body(16, 23, color: Tone.soft)),
      const SizedBox(height: 24),
      BigButton('OK', onTap: () => Navigator.of(c).pop()),
    ],
  ),
);

/// Phone and band disagree about the time. Only the person can say who is right.
class _Clocks extends StatelessWidget {
  const _Clocks(this.q);
  final ClockQuestion q;
  @override
  Widget build(BuildContext context) {
    final m = AppScope.of(context);
    String when(int unix) => '${longDate(at(unix))} ${at(unix).year}, ${clockTime(at(unix))}';
    return Side(
      top: 18,
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          Notice(
            'Is your phone right? It says ${when(q.phone)}. ${q.fromBand ? 'The band says' : 'The newest minute in this app is from'} ${when(q.other)}. '
            'Your minutes stay on the band until this is clear.',
          ),
          const SizedBox(height: 10),
          BigButton('The phone is right', kind: ButtonKind.second, onTap: m.phoneIsRight),
          const SizedBox(height: 8),
          Text('If the phone is wrong, correct its date and time in its settings and come back here.', style: Type.body(13, 18, color: Tone.soft)),
        ],
      ),
    );
  }
}
