import 'dart:math' as math;

import 'package:flutter/material.dart';

import '../charts.dart';
import '../model/app_model.dart';
import '../model/history.dart';
import '../theme.dart';
import '../widgets.dart';
import '../words.dart';

class StepsScreen extends StatelessWidget {
  const StepsScreen({super.key});

  @override
  Widget build(BuildContext context) {
    final m = AppScope.of(context), d = m.today, total = d.steps, end = d.minutes.isEmpty ? null : d.at(d.minutes.last.time);
    final week = [for (var i = 6; i >= 0; i--) m.history.dayView(addDays(d.day, -i))], most = week.fold(1, (a, x) => math.max(a, x.steps ?? 0));
    final byHour = d.stepsByHour, best = byHour.reduce(math.max), at = byHour.indexOf(best);
    final busiest = 'Most from ${clockMinutes(at * 60)} to ${clockMinutes(at * 60 + 60)}: ${thousands(best)}';
    return Scaffold(
      body: PageBody(
        children: [
          Header(title: 'Steps', sub: end == null ? 'Nothing from today yet' : 'Today, up to ${clockTime(end)}', close: true),
          Side(top: 34, child: OneLine(total == null ? '\u2013' : thousands(total), Type.huge)),
          if (total != null)
            Side(
              top: 22,
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.stretch,
                children: [
                  FourBar(100 * total / d.goals.steps),
                  const SizedBox(height: 16),
                  Text(stepsLeft(total, d.goals.steps), style: Type.body(16, 23)),
                ],
              ),
            ),
          if (total == null) Side(top: 24, child: Text('Steps show up here after the next sync.', style: Type.body(16, 23))),
          if (total != null && total > 0) ...[
            Side(top: 34, child: Text('Today by hour', style: Type.heading)),
            Side(bottom: 4, child: Text(busiest, style: Type.small)),
            Semantics(
              image: true,
              label: 'Steps by hour. $busiest',
              child: CustomPaint(size: const Size.fromHeight(168), painter: StepsPainter(byHour)),
            ),
          ],
          if (week.any((x) => x.steps != null)) ...[
            Side(top: 24, bottom: 12, child: Text('Last 7 days', style: Type.heading)),
            Side(
              child: Semantics(
                image: true,
                label:
                    'Steps on the last 7 days: ${[for (final x in week) '${longDate(x.day).split(' ').first} ${x.steps == null ? 'none' : thousands(x.steps!)}'].join(', ')}',
                child: ExcludeSemantics(
                  child: SizedBox(
                    height: 124,
                    child: Row(
                      crossAxisAlignment: CrossAxisAlignment.end,
                      children: [
                        for (final (i, x) in week.indexed) ...[
                          if (i > 0) const SizedBox(width: 8),
                          Expanded(
                            child: _Bar(day: x, most: most, last: i == 6),
                          ),
                        ],
                      ],
                    ),
                  ),
                ),
              ),
            ),
          ],
          Side(
            top: 14,
            child: ListRow(
              text: 'Daily goal',
              above: true,
              strong: true,
              trailing: Text(thousands(m.goals.steps), style: Type.number(20, 26, weight: 600)),
              onTap: () async {
                final v = await pickNumber(
                  context,
                  title: 'Daily goal',
                  text: 'Steps a day. Choose what fits you: 8,000 is only where we start.',
                  values: [for (var i = 1000; i <= 30000; i += 500) i],
                  value: m.goals.steps,
                  words: thousands,
                );
                if (v != null) await m.setGoals(steps: v);
              },
            ),
          ),
          const Spacer(),
          Side(
            top: 24,
            bottom: 24,
            child: Text(
              'Counted from the movement of your wrist. Not tested on people yet: it can miss steps while your hand is still, and count other movements as steps.',
              style: Type.note,
            ),
          ),
        ],
      ),
    );
  }
}

class _Bar extends StatelessWidget {
  const _Bar({required this.day, required this.most, required this.last});
  final DayView day;
  final int most;
  final bool last;
  @override
  Widget build(BuildContext context) {
    final s = day.steps, style = Type.body(14, 20, weight: last ? 600 : 400, color: last ? Tone.text : Tone.soft);
    return Column(
      mainAxisAlignment: MainAxisAlignment.end,
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        FittedBox(
          fit: BoxFit.scaleDown,
          child: Text(s == null ? '\u2013' : thousands(s), style: style, textScaler: TextScaler.noScaling),
        ),
        Container(
          height: math.max(3, (s ?? 0) / most * 78),
          decoration: BoxDecoration(color: last ? Tone.green : Tone.otherDays, borderRadius: BorderRadius.circular((s ?? 0) / most * 78 < 8 ? 1.5 : 4)),
        ),
        const SizedBox(height: 6),
        Text(
          shortDay(day.day),
          textAlign: TextAlign.center,
          style: style.copyWith(height: 18 / 14),
          textScaler: TextScaler.noScaling,
        ),
      ],
    );
  }
}
