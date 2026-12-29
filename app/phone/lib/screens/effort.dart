import 'dart:math' as math;

import 'package:material_ui/material_ui.dart';

import '../charts.dart';
import '../model/app_model.dart';
import '../theme.dart';
import '../widgets.dart';
import '../words.dart';

class EffortScreen extends StatelessWidget {
  const EffortScreen({super.key});
  static const _names = ['Very light', 'Light', 'Moderate', 'Hard', 'Very hard'];

  @override
  Widget build(BuildContext context) {
    final m = AppScope.of(context), d = m.today, z = d.zoneMinutes, most = math.max(1, z.reduce(math.max)), best = d.curve.highest;
    assert(_names.length == Tone.zones.length, 'labels and zone colors must have the same length');
    assert(z.length == _names.length, 'zoneMinutes must have one entry per intensity label');
    final end = d.minutes.isEmpty ? null : d.at(d.minutes.last.time);
    return Scaffold(
      body: PageBody(
        children: [
          Header(title: 'Effort', sub: end == null ? 'Nothing from today yet' : 'Strain today, up to ${clockTime(end)}', close: true),
          Side(
            top: 34,
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [OneLine(d.effortScore == null ? '\u2013' : '${d.effortScore}', Type.huge), const SizedBox(height: 22), FourBar(d.effortScore ?? 0)],
            ),
          ),
          if (end == null)
            Side(top: 24, child: Text('Minutes show up here after the next sync.', style: Type.body(16, 23)))
          else ...[
            Side(top: 34, bottom: 4, child: Text('Heart rate today', style: Type.heading)),
            Semantics(
              image: true,
              label: 'Heart rate from midnight to ${clockTime(end)}${best == null ? '' : ', highest ${best.$2.round()} at ${clockTime(d.at(best.$1))}'}',
              child: CustomPaint(size: const Size.fromHeight(168), painter: DayPainter(d)),
            ),
            Side(top: 24, bottom: 10, child: Text('Minutes by intensity', style: Type.heading)),
            for (final (i, name) in _names.indexed) ...[
              if (i > 0) const SizedBox(height: 4),
              Side(
                child: MergeSemantics(
                  child: SizedBox(
                    height: 28,
                    child: Row(
                      children: [
                        SizedBox(
                          width: 92,
                          child: FittedBox(
                            fit: BoxFit.scaleDown,
                            alignment: Alignment.centerLeft,
                            child: Text(name, style: Type.body(16, 21)),
                          ),
                        ),
                        const SizedBox(width: 12),
                        Expanded(
                          child: Container(
                            height: 12,
                            alignment: Alignment.centerLeft,
                            decoration: BoxDecoration(color: Tone.zoneTrack, borderRadius: BorderRadius.circular(3)),
                            child: FractionallySizedBox(
                              widthFactor: z[i] / most,
                              child: Container(
                                decoration: BoxDecoration(color: Tone.zones[i], borderRadius: BorderRadius.circular(3)),
                              ),
                            ),
                          ),
                        ),
                        const SizedBox(width: 12),
                        SizedBox(
                          width: 34,
                          child: FittedBox(
                            fit: BoxFit.scaleDown,
                            alignment: Alignment.centerRight,
                            child: Text('${z[i]}', style: Type.body(16, 21, weight: 500, numbers: true)),
                          ),
                        ),
                      ],
                    ),
                  ),
                ),
              ),
            ],
          ],
          Side(
            top: 14,
            child: ListRow(
              text: 'Your highest heart rate',
              above: true,
              strong: true,
              trailing: Text('${m.goals.highest}', style: Type.number(20, 26, weight: 600)),
              onTap: () async {
                final v = await pickNumber(
                  context,
                  title: 'Your highest heart rate',
                  text: 'The five steps are parts of this number. 220 minus your age is a rough guess; the highest you have really reached is better.',
                  values: [for (var i = 140; i <= 220; i++) i],
                  value: m.goals.highest,
                  words: (v) => '$v',
                );
                if (v != null) await m.setGoals(highest: v);
              },
            ),
          ),
          const Spacer(),
          Side(
            top: 20,
            bottom: 24,
            child: Text(
              'Harder minutes count more, from 1 to 5 points each. The higher you go, the slower the score climbs, so 100 is out of reach.',
              style: Type.note,
            ),
          ),
        ],
      ),
    );
  }
}
