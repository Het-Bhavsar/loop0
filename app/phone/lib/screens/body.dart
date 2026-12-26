import 'package:flutter/material.dart';
import 'package:loop0/loop0.dart' show Flag;

import '../charts.dart';
import '../model/app_model.dart';
import '../theme.dart';
import '../widgets.dart';
import '../words.dart';
import 'oxygen.dart';
import 'today.dart' show open;

class BodyScreen extends StatelessWidget {
  const BodyScreen({super.key});

  static String _state(AppModel m) {
    final v = m.live.vitals;
    if (m.link != LinkState.connected) return linkWords(m);
    if (m.charging) return 'The band is on its charger';
    if (v == null) return 'Measuring';
    if (v.flags & Flag.sensorFault != 0) return "The light sensor doesn't answer";
    if (v.flags & Flag.worn == 0) return "The band isn't on your wrist";
    if (v.confidence < 50 || v.hrX10 == 0) return 'Weak signal. Rest your arm';
    return v.confidence < 75 ? 'Measured just now, fair signal' : 'Measured just now, clear signal';
  }

  @override
  Widget build(BuildContext context) {
    final m = AppScope.of(context), d = m.today, n = d.night, still = MediaQuery.disableAnimationsOf(context);
    final rows = [
      ('Resting heart', n?.night.rest?.round().toString(), 'bpm', d.compare((x) => x.night.rest, floor: 1.5)),
      ('Variability', n?.night.hrv?.toString(), 'ms', d.compare((x) => x.night.hrv, floor: 3)),
      ('Lowest at night', n?.lowest?.toString(), 'bpm', d.compare((x) => x.lowest, floor: 1.5)),
      ('Skin temperature', null, '°C', d.compare((x) => x.temperature, floor: 0.15)),
      ('Movement asleep', n?.moving.toString(), 'min', d.compare((x) => x.moving, floor: 3)),
    ];
    final known = d.before.length;
    return PageBody(
      bottom: false,
      children: [
        ListenableBuilder(
          listenable: m.live,
          builder: (context, _) {
            final v = m.live.vitals, good = v != null && v.flags & Flag.worn != 0 && v.confidence >= 50 && v.hrX10 > 0 && !m.charging;
            return Column(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                Header(title: 'Body', sub: _state(m)),
                Side(
                  top: 34,
                  child: Semantics(
                    label: good ? '${(v.hrX10 / 10).round()} beats a minute' : 'No heart rate now',
                    excludeSemantics: true,
                    child: Row(
                      crossAxisAlignment: CrossAxisAlignment.end,
                      children: [
                        Text(good ? '${(v.hrX10 / 10).round()}' : '\u2013', style: Type.huge, textScaler: TextScaler.noScaling),
                        const SizedBox(width: 14),
                        Flexible(
                          child: Text('beats\na minute', style: Type.body(16, 21, color: Tone.soft)),
                        ),
                      ],
                    ),
                  ),
                ),
                const SizedBox(height: 22),
                // with reduced motion the wave stands still and changes once every five seconds
                RepaintBoundary(
                  child: CustomPaint(size: const Size.fromHeight(96), painter: WavePainter(still ? _still(m.live) : m.live.wave, Live.length)),
                ),
                const SizedBox(height: 4),
              ],
            );
          },
        ),
        Side(
          top: 22,
          child: ListRow(
            text: 'Blood oxygen',
            above: true,
            label: m.oxygen == null ? 'Blood oxygen, measure' : 'Blood oxygen, ${m.oxygen} per cent, estimated',
            trailing: Row(
              mainAxisSize: MainAxisSize.min,
              children: [
                Text(m.oxygen == null ? 'Measure' : '${m.oxygen}%, estimated', style: Type.body(16, 21, weight: 600)),
                const SizedBox(width: 10),
                ListRow.arrow,
              ],
            ),
            onTap: () => open(context, const OxygenScreen()),
          ),
        ),
        Side(top: 30, bottom: 4, child: Text(n == null ? 'Nothing from last night' : 'Last night against your usual', style: Type.heading)),
        for (final (name, value, unit, c) in rows)
          Side(
            child: MergeSemantics(
              child: Container(
                constraints: const BoxConstraints(minHeight: 52),
                decoration: const BoxDecoration(
                  border: Border(bottom: BorderSide(color: Tone.line)),
                ),
                child: Row(
                  children: [
                    Expanded(child: Text(name, style: Type.body(16, 21))),
                    const SizedBox(width: 12),
                    Semantics(
                      label: c == null
                          ? 'no usual range yet'
                          : c.place.abs() <= 1
                          ? 'inside your usual range'
                          : (c.place > 0 ? 'above your usual range' : 'below your usual range'),
                      child: CustomPaint(size: const Size(96, 20), painter: RangePainter(c?.place)),
                    ),
                    const SizedBox(width: 12),
                    SizedBox(
                      width: 78,
                      child: FittedBox(
                        fit: BoxFit.scaleDown,
                        alignment: Alignment.centerRight,
                        child: Text.rich(
                          TextSpan(
                            text: unit == '°C' ? (c == null ? '\u2013' : signed(c.value - c.usual, 1)) : value ?? '\u2013',
                            style: Type.body(16, 21, weight: 600, numbers: true),
                            children: [
                              TextSpan(
                                text: ' $unit',
                                style: Type.body(16, 21, color: Tone.soft),
                              ),
                            ],
                          ),
                        ),
                      ),
                    ),
                  ],
                ),
              ),
            ),
          ),
        Side(
          top: 14,
          bottom: 14,
          child: Text(
            known >= 7
                ? 'The green stretch is your own range over $known nights.'
                : 'Your own range shows up after seven nights. So far there ${known == 1 ? 'is one' : 'are $known'}.',
            style: Type.note,
          ),
        ),
      ],
    );
  }

  static List<double> _held = const [];
  static DateTime _heldAt = DateTime(2000);
  static List<double> _still(Live l) {
    if (l.wave.isEmpty) return _held = const [];
    final now = DateTime.now();
    if (l.wave.length < Live.length || now.difference(_heldAt).inSeconds >= 5) {
      _held = [...l.wave];
      _heldAt = now;
    }
    return _held;
  }
}
