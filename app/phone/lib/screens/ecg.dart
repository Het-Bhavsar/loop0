import 'dart:math' as math;

import 'package:flutter/material.dart';

import '../charts.dart';
import '../model/app_model.dart';
import '../model/exports.dart';
import '../model/history.dart';
import '../model/store.dart';
import '../theme.dart';
import '../widgets.dart';
import '../words.dart';
import 'today.dart' show open;

String ecgLead(EcgRecording r, DateTime now) =>
    '${dayOf(r.when) == dayOf(now) ? 'Today' : longDate(r.when)} at ${clockTime(r.when)}, ${r.seconds.round()} seconds.${r.simulated ? ' Made-up signal.' : ''}';

/// Asks for the wrist. It decides which way up the trace is.
Future<Wrist?> askWrist(BuildContext context, {bool saved = false}) => sheet<Wrist>(
  context,
  (c) => Column(
    crossAxisAlignment: CrossAxisAlignment.stretch,
    mainAxisSize: MainAxisSize.min,
    children: [
      Text(saved ? 'Which wrist wore the band?' : 'Which wrist wears the band?', style: Type.title),
      const SizedBox(height: 8),
      Text('The ECG is upside down when this is wrong.', style: Type.body(16, 23, color: Tone.soft)),
      const SizedBox(height: 24),
      ButtonPair(
        BigButton('Left wrist', kind: ButtonKind.second, onTap: () => Navigator.of(c).pop(Wrist.left)),
        BigButton('Right wrist', kind: ButtonKind.second, onTap: () => Navigator.of(c).pop(Wrist.right)),
      ),
    ],
  ),
);

Future<void> chooseWrist(BuildContext context) async {
  final m = AppScope.read(context), w = await askWrist(context);
  if (w != null) await m.setWrist(w);
}

Future<void> _start(BuildContext context) async {
  final m = AppScope.read(context);
  if (m.wrist == null) await chooseWrist(context);
  if (m.wrist != null) await m.startEcg();
}

class EcgScreen extends StatelessWidget {
  const EcgScreen({super.key});

  @override
  Widget build(BuildContext context) {
    final m = AppScope.of(context), step = m.ecgStep, last = m.ecgSaved;
    // a band that is put on its charger, or taken off it, changes this screen without a touch
    final charging = step == EcgStep.charging && m.charging || step == EcgStep.ready && m.charging;
    final (title, lead) = charging
        ? ('Take the band off charge', '')
        : switch (step) {
            EcgStep.check => ('Hands off the metal', 'Checking that the metal is not touching the wrist that wears the band.'),
            EcgStep.touch => ('Now touch the metal pad', 'Rest one finger of your other hand on it and leave it there.'),
            EcgStep.recording => ('Keep still', 'Keep your finger on the metal pad and your arm resting. Lifting it stops the recording.'),
            EcgStep.done => ('Recording saved', ecgLead(last!, m.clock())),
            EcgStep.problem => (m.ecgTitle, m.ecgText),
            EcgStep.ready || EcgStep.charging => (
              'Take an ECG',
              'Sit down and rest your arm on a table. When we ask, rest a finger of your other hand on the metal pad in the side of the band.',
            ),
          };
    final busy = step == EcgStep.check || step == EcgStep.touch || step == EcgStep.recording;
    final trace = !charging && (step == EcgStep.recording || step == EcgStep.done) ? m.ecgShown : const <int?>[];
    // a short phone, or large text: the empty trace gives its place to the picture that shows where the finger goes
    final short = MediaQuery.sizeOf(context).height / MediaQuery.textScalerOf(context).scale(1) < 720, idle = trace.isEmpty && step != EcgStep.recording;
    final body = PageBody(
      bottom: false,
      children: [
        ConstrainedBox(
          constraints: BoxConstraints(minHeight: 150 + MediaQuery.paddingOf(context).top),
          child: Padding(
            padding: EdgeInsets.fromLTRB(Gap.side, Gap.top + MediaQuery.paddingOf(context).top, Gap.side, 14),
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Row(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    Expanded(
                      child: Semantics(header: true, liveRegion: true, child: Text(title, style: Type.display(28, 34, spacing: -0.4))),
                    ),
                    if (!busy && m.store.ecgs.isNotEmpty)
                      SizedBox(
                        height: 39, // the touch area starts at the top of the title and ends in the gap below it
                        child: TextLink('Saved ${m.store.ecgs.length}', onTap: () => open(context, const RecordingsScreen())),
                      ),
                  ],
                ),
                if (lead.isNotEmpty) ...[const SizedBox(height: 6), Text(lead, style: Type.body(16, 23, color: Tone.soft))],
              ],
            ),
          ),
        ),
        if (!short || !idle)
          Semantics(
            image: true,
            label: 'ECG trace. One strong square is one second and one millivolt',
            child: CustomPaint(size: Size.fromHeight(short ? 168 : 230), painter: EcgPainter(trace)),
          ),
        Expanded(
          child: ConstrainedBox(
            constraints: const BoxConstraints(minHeight: 200),
            child: switch (step) {
              _ when charging => Side(
                top: 26,
                child: Text("The band is charging. For your safety it won't record an ECG while power is connected.", style: Type.body(17, 25)),
              ),
              EcgStep.recording => Side(
                top: 26,
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    Text(
                      '${math.max(1, AppModel.ecgSeconds - m.ecg.length ~/ 250)}',
                      style: Type.huge,
                      textScaler: TextScaler.noScaling,
                      semanticsLabel: '${math.max(1, AppModel.ecgSeconds - m.ecg.length ~/ 250)}',
                    ),
                    const SizedBox(height: 18),
                    Text('seconds left', style: Type.body(16, 22, color: Tone.soft)),
                  ],
                ),
              ),
              EcgStep.done => _Done(last!),
              EcgStep.problem => const FingerPicture(finger: true),
              _ => FingerPicture(finger: step != EcgStep.check),
            },
          ),
        ),
      ],
    );
    // the button stays in sight, also when the rest has to scroll
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        Expanded(child: body),
        if (!charging && (step == EcgStep.ready || step == EcgStep.problem))
          Side(
            child: ListRow(
              text: m.wrist == null ? 'Which wrist wears the band?' : 'Band on your ${m.wrist!.name} wrist',
              trailing: ListRow.arrow,
              below: false,
              height: Gap.touch,
              onTap: () => chooseWrist(context),
            ),
          ),
        Side(
          top: 14,
          bottom: 14,
          child: step == EcgStep.done && !charging
              ? ButtonPair(
                  BigButton('Record again', onTap: () => _start(context)),
                  BigButton('Share', kind: ButtonKind.second, onTap: () => shareEcg(context, last!)),
                )
              : BigButton(
                  busy ? 'Stop' : (step == EcgStep.problem ? 'Try again' : 'Start 30 seconds'),
                  onTap: charging ? null : (busy ? m.stopEcg : () => _start(context)),
                ),
        ),
      ],
    );
  }
}

class _Done extends StatelessWidget {
  const _Done(this.recording);
  final EcgRecording recording;
  @override
  Widget build(BuildContext context) => Side(
    top: 26,
    child: Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        if (recording.bpm != null) ...[
          Row(
            crossAxisAlignment: CrossAxisAlignment.end,
            children: [
              Text('${recording.bpm}', style: Type.number(92, 75, spacing: -3.2), textScaler: TextScaler.noScaling),
              const SizedBox(width: 14),
              Flexible(
                child: Text('beats\na minute', style: Type.body(16, 21, color: Tone.soft)),
              ),
            ],
          ),
          const SizedBox(height: 22),
        ],
        Text(
          '${ecgQuality(recording)} '
          '${recording.clean.mainsHz == null ? '' : 'Hum from mains cables was taken out. '}'
          "This app doesn't judge heart rhythm. To have it read, share the recording with a doctor.",
          style: Type.body(16, 23),
        ),
        const SizedBox(height: 10),
        ListRow(
          text: recording.wrist == null ? 'Which wrist wore the band?' : 'Band on the ${recording.wrist!.name} wrist',
          trailing: ListRow.arrow,
          below: false,
          onTap: () async {
            final m = AppScope.read(context), w = await askWrist(context, saved: true);
            if (w != null) await m.setEcgWrist(recording, w);
          },
        ),
      ],
    ),
  );
}

/// A recording with a hole in it is never called clear.
String ecgQuality(EcgRecording r) => r.lost > 0
    ? 'Saved with gaps: ${seconds(r.lost)} did not reach the phone. The trace is left open there${r.bpm == null ? '' : ', and no beat is counted across it'}. Keep the band near the phone and record again.'
    : r.bpm == null
    ? "Saved, but the beats aren't clear enough to count. A dry finger and a resting arm help."
    : 'Saved with a clear signal.';

Future<void> shareEcg(BuildContext context, EcgRecording r) async {
  final t = r.when, name = 'LOOP0-ECG-${t.year}-${'${t.month}'.padLeft(2, '0')}-${'${t.day}'.padLeft(2, '0')}-${clockTime(t).replaceAll(':', '')}';
  final pdf = await sheet<bool>(
    context,
    (c) => Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      mainAxisSize: MainAxisSize.min,
      children: [
        Text('Share this ECG', style: Type.title),
        const SizedBox(height: 8),
        Text('It leaves the app only through what you choose next.', style: Type.body(16, 23, color: Tone.soft)),
        const SizedBox(height: 24),
        BigButton('Page to print or share (PDF)', onTap: () => Navigator.of(c).pop(true)),
        const SizedBox(height: 10),
        BigButton('Numbers as a table (CSV)', kind: ButtonKind.second, onTap: () => Navigator.of(c).pop(false)),
      ],
    ),
  );
  if (pdf == null) return;
  try {
    await shareFiles(pdf ? {'$name.pdf': ecgPdf(r)} : {'$name.csv': utf8Bytes(ecgCsv(r))});
  } catch (_) {
    if (!context.mounted) return;
    await sheet<void>(
      context,
      (c) => Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        mainAxisSize: MainAxisSize.min,
        children: [
          Text("That didn't work", style: Type.title),
          const SizedBox(height: 8),
          Text('The recording is still here. Look whether the phone has room left, then share it again.', style: Type.body(16, 23, color: Tone.soft)),
          const SizedBox(height: 24),
          BigButton('OK', onTap: () => Navigator.of(c).pop()),
        ],
      ),
    );
  }
}

class RecordingsScreen extends StatelessWidget {
  const RecordingsScreen({super.key});
  @override
  Widget build(BuildContext context) {
    final m = AppScope.of(context), all = m.store.ecgs;
    return Scaffold(
      body: PageBody(
        children: [
          Header(title: 'ECG recordings', sub: 'Kept on this phone only', close: true),
          const SizedBox(height: 20),
          if (all.isEmpty) Side(child: Text('There are no recordings.', style: Type.body(16, 23))),
          for (final r in all)
            Side(
              child: ListRow(
                text: '${longDate(r.when)}, ${clockTime(r.when)}',
                height: Gap.row,
                trailing: Row(
                  children: [
                    Text(r.bpm == null ? '\u2013' : '${r.bpm} bpm', style: Type.body(16, 21, weight: 600)),
                    const SizedBox(width: 10),
                    ListRow.arrow,
                  ],
                ),
                onTap: () => open(context, RecordingScreen(recording: r)),
              ),
            ),
          const SizedBox(height: 24),
        ],
      ),
    );
  }
}

class RecordingScreen extends StatelessWidget {
  const RecordingScreen({super.key, required this.recording});
  final EcgRecording recording;
  @override
  Widget build(BuildContext context) {
    final m = AppScope.of(context), r = m.store.ecgs.firstWhere((x) => x.time == recording.time, orElse: () => recording);
    return Scaffold(
      body: PageBody(
        children: [
          Header(title: 'ECG', sub: ecgLead(r, m.clock()), close: true),
          const SizedBox(height: 24),
          Semantics(
            image: true,
            label: 'The whole recording. Swipe sideways to move through it',
            child: SizedBox(
              height: 230,
              child: SingleChildScrollView(
                scrollDirection: Axis.horizontal,
                child: CustomPaint(
                  size: Size(math.max(MediaQuery.sizeOf(context).width, r.seconds * EcgPainter.second), 230),
                  painter: EcgPainter(r.shown, from: 0),
                ),
              ),
            ),
          ),
          _Done(r),
          const Spacer(),
          Side(top: 24, child: BigButton('Share', onTap: () => shareEcg(context, r))),
          Side(
            top: 10,
            bottom: 24,
            child: BigButton(
              'Delete',
              kind: ButtonKind.second,
              onTap: () async {
                final go = Navigator.of(context);
                if (!await confirm(context, title: 'Delete this recording?', text: 'It is only on this phone, so it cannot be brought back.', yes: 'Delete')) {
                  return;
                }
                await m.deleteEcg(r);
                go.pop();
              },
            ),
          ),
        ],
      ),
    );
  }
}
