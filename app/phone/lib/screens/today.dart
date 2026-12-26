import 'package:flutter/material.dart';

import '../model/app_model.dart';
import '../theme.dart';
import '../widgets.dart';
import '../words.dart';
import 'effort.dart';
import 'ready.dart';
import 'sleep.dart';
import 'steps.dart';

void open(BuildContext context, Widget screen) => Navigator.of(context).push(MaterialPageRoute<void>(builder: (_) => screen));

class TodayScreen extends StatelessWidget {
  const TodayScreen({super.key, required this.toBody, required this.toBand});
  final VoidCallback toBody, toBand;

  @override
  Widget build(BuildContext context) {
    final m = AppScope.of(context),
        d = m.today,
        pulse = d.pulse,
        ready = d.readyScore?.score,
        first = m.syncing != null && m.syncedAt == null,
        counting = !first && ready == null && d.night != null && d.nightsKnown < 7;
    final sub = d.simulated ? '${longDate(d.day)}, made-up data' : longDate(d.day), drop = Header.extra(context, title: 'Today', sub: sub);
    return PageBody(
      bottom: false,
      children: [
        Stack(
          children: [
            SizedBox(
              height: BandPicture.height(context, 344, 522, drop),
              width: double.infinity,
              child: BandPicture(drop: drop, left: 6, top: 92, width: 462, label: 'The band: black knit in a dark frame with four small lights at its end'),
            ),
            Header(
              title: 'Today',
              sub: sub,
              onPicture: true,
              trailing: m.battery == null
                  ? null
                  : Transform.translate(
                      offset: const Offset(0, -8),
                      child: Tap(
                        onTap: toBand,
                        label: 'Band battery ${m.battery} percent. Open band',
                        child: Container(
                          height: Gap.touch,
                          constraints: const BoxConstraints(minWidth: Gap.touch),
                          alignment: Alignment.centerRight,
                          child: Center(widthFactor: 1, child: Text('${m.battery}%', style: Type.body(15, 20, weight: 600))),
                        ),
                      ),
                    ),
            ),
          ],
        ),
        Side(
          top: 25,
          child: Tap(
            onTap: () => open(context, const ReadyScreen()),
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                Row(
                  crossAxisAlignment: CrossAxisAlignment.end,
                  children: [
                    Text(
                      ready != null ? '$ready' : (counting ? '${d.nightsKnown + 1}' : '\u2013'),
                      style: Type.number(104, 85, spacing: -3.6),
                      textScaler: TextScaler.noScaling,
                    ),
                    const SizedBox(width: 14),
                    Flexible(
                      child: Column(
                        crossAxisAlignment: CrossAxisAlignment.start,
                        children: [
                          Text(counting ? 'of 8 nights' : 'Ready', style: Type.display(24, 26)),
                          Text('Recovery score', style: Type.small),
                        ],
                      ),
                    ),
                  ],
                ),
                const SizedBox(height: 18),
                FourBar(ready ?? (counting ? (d.nightsKnown + 1) * 12.5 : 0)),
                const SizedBox(height: 16),
                Text(
                  todaySentence(d, hasBand: m.hasBand, downloading: first),
                  style: Type.body(16, 23),
                ),
              ],
            ),
          ),
        ),
        if (m.clockQuestion != null || m.undated + m.lost > 0)
          Side(
            top: 18,
            child: Tap(
              onTap: toBand,
              child: Notice(
                m.clockQuestion != null
                    ? "Phone and band don't agree about the time, so no new minutes come in. Tap to sort it out."
                    : 'Some minutes from the band are missing here. Tap to see why.',
              ),
            ),
          ),
        const SizedBox(height: 18),
        Side(
          child: _Score(name: 'Effort', sub: 'Strain so far today', score: d.effortScore, onTap: () => open(context, const EffortScreen())),
        ),
        Side(
          child: _Row(
            name: 'Heart rate',
            sub: pulse == null ? (first ? 'Not here yet' : 'No pulse today yet') : 'At ${clockTime(d.at(pulse.time))}. Tap for live',
            value: pulse == null ? '\u2013' : '${(pulse.hrX10 / 10).round()}',
            unit: 'beats a minute',
            onTap: toBody,
          ),
        ),
        Side(
          child: _Row(
            name: 'Steps',
            sub: d.steps == null
                ? (first ? 'Not here yet' : 'Nothing from today yet')
                : (d.steps! >= d.goals.steps ? 'Goal reached' : 'Goal ${thousands(d.goals.steps)}'),
            value: d.steps == null ? '\u2013' : thousands(d.steps!),
            wide: true,
            onTap: () => open(context, const StepsScreen()),
          ),
        ),
        Side(
          bottom: 12,
          child: _Score(
            name: 'Sleep',
            sub: d.night == null ? (first ? 'Not here yet' : 'Nothing from last night') : hours(d.night!.night.asleep),
            score: d.sleep,
            onTap: () => open(context, const SleepScreen()),
          ),
        ),
      ],
    );
  }
}

class _Score extends StatelessWidget {
  const _Score({required this.name, required this.sub, required this.score, required this.onTap});
  final String name, sub;
  final int? score;
  final VoidCallback onTap;
  @override
  Widget build(BuildContext context) =>
      _Row(name: name, sub: sub, value: score == null ? '\u2013' : '$score', bar: FourBar(score ?? 0, small: true), onTap: onTap);
}

class _Row extends StatelessWidget {
  const _Row({required this.name, required this.sub, required this.value, required this.onTap, this.bar, this.unit = '', this.wide = false});
  final String name, sub, value, unit;
  final Widget? bar;
  final VoidCallback onTap;

  /// room for five digits
  final bool wide;
  @override
  Widget build(BuildContext context) => Tap(
    onTap: onTap,
    label: '$name, $sub, ${value == '\u2013' ? 'nothing yet' : '$value $unit'.trim()}',
    child: Container(
      constraints: const BoxConstraints(minHeight: 74),
      decoration: const BoxDecoration(
        border: Border(top: BorderSide(color: Tone.line)),
      ),
      child: Row(
        children: [
          Expanded(
            child: Column(
              mainAxisSize: MainAxisSize.min,
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Text(name, style: Type.body(17, 23, weight: 500)),
                Text(sub, style: Type.small),
              ],
            ),
          ),
          if (bar != null) ...[const SizedBox(width: 16), SizedBox(width: 92, child: bar)],
          const SizedBox(width: 16),
          SizedBox(
            width: wide ? 116 : 52,
            child: FittedBox(
              fit: BoxFit.scaleDown, // 100 is wider than any two digits
              alignment: Alignment.centerRight,
              child: Text(value, style: Type.number(34, 28, spacing: -1.2), textScaler: TextScaler.noScaling),
            ),
          ),
        ],
      ),
    ),
  );
}
