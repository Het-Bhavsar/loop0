import 'dart:math' as math;

import 'package:material_ui/material_ui.dart';

import '../model/app_model.dart';
import '../model/history.dart';
import '../theme.dart';
import '../widgets.dart';
import '../words.dart';

/// Whole points that add up to the score on screen.
List<int> readyPoints(List<double> parts, int score) {
  final out = [for (final p in parts) p.round()], off = score - out.reduce((a, b) => a + b);
  if (off.abs() != 1 || score == 0 || score == 100) return out; // cut off at 0 or 100: the parts are what they are
  var k = 1;
  for (var i = 1; i < parts.length; i++) {
    if ((parts[i] - out[i]) * off > (parts[k] - out[k]) * off) k = i;
  }
  out[k] += off;
  return out;
}

class ReadyScreen extends StatelessWidget {
  const ReadyScreen({super.key});

  static String _against(num value, num usual, String unit) => value > usual
      ? 'Above your usual $usual$unit'
      : value < usual
      ? 'Below your usual $usual$unit'
      : 'Your usual';

  @override
  Widget build(BuildContext context) {
    final m = AppScope.of(context), d = m.today, r = d.readyScore, n = d.night?.night, split = (d.slept?.parts.length ?? 0) > 1;
    final week = [for (var i = 6; i >= 0; i--) m.history.dayView(addDays(d.day, -i))];
    final counting = r == null && n != null && d.nightsKnown < 7;
    return Scaffold(
      body: PageBody(
        children: [
          Header(title: 'Ready', sub: 'Recovery score, ${longDate(d.day)}', close: true),
          Side(
            top: 34,
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                OneLine(r != null ? '${r.score}' : (counting ? '${d.nightsKnown + 1}' : '\u2013'), Type.huge),
                const SizedBox(height: 22),
                FourBar(r?.score ?? (counting ? (d.nightsKnown + 1) * 12.5 : 0)),
              ],
            ),
          ),
          if (r == null)
            Side(
              top: 24,
              child: Text('${counting ? 'of 8 nights. ' : ''}${todaySentence(d, hasBand: m.hasBand)}', style: Type.body(16, 23)),
            )
          else ...[
            Side(top: 34, bottom: 6, child: Text('How we got ${r.score}', style: Type.heading)),
            Side(
              child: Column(
                children: [
                  for (final (i, (name, note)) in [
                    ('Everyone starts at', 'Before we look at your night'),
                    ('Variability ${n!.hrv} ms', _against(n.hrv!, d.usualHrv.round(), '')),
                    ('Resting heart ${n.rest!.round()} bpm', _against(n.rest!.round(), d.usualRest.round(), '')),
                    (
                      '${split ? 'Longest sleep' : 'Sleep'} ${hours(n.asleep)}',
                      split
                          ? 'Only the longest part counts here. You need ${hours(d.goals.need)}'
                          : (d.slept!.napsBefore.isEmpty ? 'You need about ${hours(d.goals.need)}' : 'Naps do not count here. You need ${hours(d.goals.need)}'),
                    ),
                  ].indexed)
                    _Part(name: name, note: note, points: readyPoints([r.start, r.variability, r.restingHeart, r.sleep], r.score)[i], start: i == 0),
                ],
              ),
            ),
          ],
          if (week.any((x) => x.readyScore != null)) ...[
            Side(top: 24, bottom: 12, child: Text('This week', style: Type.heading)),
            Side(
              child: Semantics(
                image: true,
                label: 'Ready this week: ${[for (final x in week) '${longDate(x.day).split(' ').first} ${x.readyScore?.score ?? 'none'}'].join(', ')}',
                child: ExcludeSemantics(
                  child: SizedBox(
                    height: 124,
                    child: Row(
                      crossAxisAlignment: CrossAxisAlignment.end,
                      children: [
                        for (final (i, x) in week.indexed) ...[
                          if (i > 0) const SizedBox(width: 8),
                          Expanded(
                            child: _Bar(day: x, last: i == 6),
                          ),
                        ],
                      ],
                    ),
                  ),
                ),
              ),
            ),
          ],
          const Spacer(),
          Side(
            top: 24,
            bottom: 24,
            child: Text('The formula is open: you can read it and change it. It has not been tested against health outcomes.', style: Type.note),
          ),
        ],
      ),
    );
  }
}

class _Part extends StatelessWidget {
  const _Part({required this.name, required this.note, required this.points, required this.start});
  final String name, note;
  final int points;
  final bool start;
  @override
  Widget build(BuildContext context) => MergeSemantics(
    child: Container(
      padding: const EdgeInsets.symmetric(vertical: 10),
      decoration: const BoxDecoration(
        border: Border(bottom: BorderSide(color: Tone.line)),
      ),
      child: Row(
        children: [
          Expanded(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Text(name, style: Type.body(16, 21, weight: 500)),
                Text(note, style: Type.small),
              ],
            ),
          ),
          const SizedBox(width: 16),
          Text(start ? '$points' : signed(points), style: Type.number(24, 28, color: start ? Tone.soft : (points > 0 ? Tone.green : Tone.text))),
        ],
      ),
    ),
  );
}

class _Bar extends StatelessWidget {
  const _Bar({required this.day, required this.last});
  final DayView day;
  final bool last;
  @override
  Widget build(BuildContext context) {
    final s = day.readyScore?.score, style = Type.body(14, 20, weight: last ? 600 : 400, color: last ? Tone.text : Tone.soft);
    return Column(
      mainAxisAlignment: MainAxisAlignment.end,
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        Text(s == null ? '\u2013' : '$s', textAlign: TextAlign.center, style: style, textScaler: TextScaler.noScaling),
        Container(
          height: s == null ? 3 : math.max(3, s * 0.8),
          decoration: BoxDecoration(color: last ? Tone.green : Tone.otherDays, borderRadius: BorderRadius.circular(s == null ? 1.5 : 4)),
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
