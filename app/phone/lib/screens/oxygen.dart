import 'dart:math' as math;

import 'package:flutter/material.dart';

import '../model/app_model.dart';
import '../model/history.dart';
import '../theme.dart';
import '../widgets.dart';
import '../words.dart';

String oxygenWhen(DateTime t, DateTime now) => '${dayOf(t) == dayOf(now) ? 'Today' : longDate(t)} at ${clockTime(t)}';

/// Blood oxygen on request. The number is an estimate and the screen always says so.
class OxygenScreen extends StatelessWidget {
  const OxygenScreen({super.key});

  @override
  Widget build(BuildContext context) {
    final m = AppScope.of(context), step = m.oxygenStep, busy = step == OxygenStep.measuring, last = m.oxygen, when = m.oxygenAt;
    final (sub, text) = switch (step) {
      OxygenStep.measuring => ('Keep still', 'Rest your arm on a table with your hand loose.'),
      OxygenStep.problem => (m.oxygenTitle, m.oxygenText),
      _ when last != null && when != null => (
        '${oxygenWhen(when, m.clock())}${m.simulated ? ', made-up signal' : ''}',
        'This is an estimate and can be wrong by many per cent. A loose band reads too high. LOOP\u00D8 has not been compared with a real oximeter yet.',
      ),
      _ => ('35 seconds, arm resting', 'Wear the band snugly, a finger above your wrist bone. A loose band reads too high. Rest your arm on a table.'),
    };
    final number = busy ? '${math.max(1, (35 * (100 - m.oxygenProgress) / 100).ceil())}' : (step == OxygenStep.problem || last == null ? '\u2013' : '$last');
    final unit = busy ? 'seconds\nleft' : 'per cent,\nestimated';
    return PopScope(
      onPopInvokedWithResult: (_, _) => m.stopOxygen(),
      child: Scaffold(
        body: PageBody(
          children: [
            Header(title: 'Blood oxygen', sub: sub, close: true),
            Side(
              top: 34,
              child: Semantics(
                liveRegion: !busy,
                label: busy ? 'Measuring' : (number == '\u2013' ? 'No reading' : '$number per cent, estimated'),
                excludeSemantics: true,
                child: Row(
                  crossAxisAlignment: CrossAxisAlignment.end,
                  children: [
                    Text(number, style: Type.huge, textScaler: TextScaler.noScaling),
                    const SizedBox(width: 14),
                    Flexible(
                      child: Text(unit, style: Type.body(16, 21, color: Tone.soft)),
                    ),
                  ],
                ),
              ),
            ),
            Side(top: 30, child: Text(text, style: Type.body(17, 25))),
            const Spacer(),
            Side(
              top: 24,
              child: Text(
                "For research and curiosity. Don't use it to decide about your health. If you feel short of breath, get medical help whatever it says.",
                style: Type.note,
              ),
            ),
            Side(
              top: 16,
              bottom: 24,
              child: BigButton(
                busy
                    ? 'Stop'
                    : step == OxygenStep.problem
                    ? 'Try again'
                    : (last == null ? 'Measure' : 'Measure again'),
                onTap: busy ? m.stopOxygen : m.startOxygen,
              ),
            ),
          ],
        ),
      ),
    );
  }
}
