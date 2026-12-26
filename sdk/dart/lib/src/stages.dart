import 'dart:math' as math;

import 'protocol.dart';
import 'scores.dart';
import 'sleep_model.dart';

enum Stage { awake, light, deep, rem }

double _mean(List<double> v) => v.fold(0.0, (a, b) => a + b) / v.length;
double _sd(List<double> v) {
  final m = _mean(v);
  return math.sqrt(v.fold(0.0, (a, b) => a + (b - m) * (b - m)) / v.length);
}

double _pct(List<double> s, double p) {
  final q = p * (s.length - 1), a = q.floor();
  return s[a] + (q - a) * (s[math.min(a + 1, s.length - 1)] - s[a]);
}

List<double> _win(List<double> x, int w, double Function(List<double>) f) => [
  for (var i = 0; i < x.length; i++) f([for (var j = i - w; j <= i + w; j++) x[j.clamp(0, x.length - 1)]]),
];

/// Estimates the sleep stage of every minute of [n], the result of night() on the same log. Null when the pulse is missing in more than 4 of 10 minutes.
/// A rough estimate: on 28 people it had never seen, 63 of 100 minutes matched a sleep lab, and calling every minute light would match 57.
/// Never tried on a LOOPØ band. Same rules as stages() in the Python SDK. How it was trained and how good it is: docs/sleep-and-rhythm.md.
List<Stage>? stages(List<LogRecord> log, Night n) {
  // the stretch that holds this night: after a restart the same times may come twice
  final part = stretches(log).where((p) => p.any((r) => r.time == n.start) && p.any((r) => r.time == n.end - 60)).firstOrNull;
  if (part == null) return null;
  final rec = [
    for (final r in part)
      if (r.time >= n.start && r.time < n.end) r,
  ];
  final size = n.inBed, hr10 = List.filled(size, 0), mv = List.filled(size, 0.0), up = List.filled(size, 1.0), kept = List.filled(rec.length, false);
  for (var i = 0; i < rec.length; i++) {
    if (rec[i].flags & Flag.asleep == 0) continue;
    for (var k = i; k >= 0 && rec[i].time - rec[k].time <= 330; k--) {
      kept[k] = true;
    }
  }
  for (var i = 0; i < rec.length; i++) {
    final j = math.min(size - 1, ((rec[i].time - n.start) / 60 + .5).floor());
    hr10[j] = rec[i].hrX10;
    mv[j] = rec[i].flags & Flag.moving != 0 ? 1 : 0;
    if (kept[i]) up[j] = 0;
  }
  final have = [
    for (var i = 0; i < size; i++)
      if (hr10[i] > 0) i,
  ];
  if (have.length < .6 * size) return null;
  final hr = List.filled(size, 0.0);
  for (var i = 0, k = 0; i < size; i++) {
    while (k + 1 < have.length && have[k + 1] <= i) {
      k++;
    }
    final a = have[k], b = have[math.min(k + 1, have.length - 1)];
    hr[i] = (i <= a || a == b ? hr10[a] : hr10[a] + (hr10[b] - hr10[a]) * (i - a) / (b - a)) / 10;
  }
  final s = [...hr]..sort(), mid = _pct(s, .5), spread = math.max(2.0, _pct(s, .75) - _pct(s, .25));
  final z = [for (final v in hr) ((v - mid) / spread).clamp(-4.0, 4.0)], step = [for (var i = 0; i < size; i++) (hr[i] - hr[math.max(0, i - 1)]).abs()];
  List<double> log_(List<double> v, double c) => [for (final a in v) math.log(a + c)];
  List<double> hours(double Function(double) f) => [for (var i = 0; i < size; i++) f(i / 60)];
  final f = [
    z,
    for (final w in [2, 7, 20]) _win(z, w, _mean),
    for (final w in [2, 5, 12]) log_(_win(hr, w, _sd), .3),
    log_(_win(step, 4, _mean), .2),
    mv,
    _win(mv, 1, (v) => v.reduce(math.max)),
    for (final w in [3, 10, 20]) _win(mv, w, _mean),
    hours((t) => math.min(t, 8) / 4),
    hours((t) => math.exp(-3 * t)),
    hours((t) => math.sin(2 * math.pi * t / 1.5)),
    hours((t) => math.cos(2 * math.pi * t / 1.5)),
    up,
    _win(up, 3, _mean),
  ];
  // how well each stage fits each minute, then the whole night at once, forwards and backwards
  final p = [
    for (var i = 0; i < size; i++)
      () {
        final v = <double>[
          for (var c = 0; c < 4; c++)
            () {
              var a = stageBias[c];
              for (var k = 0; k < f.length; k++) {
                a += stageWeights[c][k] * f[k][i];
              }
              return a;
            }(),
        ];
        final top = v.reduce(math.max);
        return [for (final a in v) math.exp(.5 * (a - top))];
      }(),
  ];
  List<double> norm(List<double> v) {
    final t = v.reduce((a, b) => a + b);
    return [for (final a in v) a / t];
  }

  const first = [.45, .53, .01, .01], four = [0, 1, 2, 3];
  final fw = [
    norm([for (final c in four) first[c] * p[0][c]]),
  ];
  for (var i = 1; i < size; i++) {
    fw.add(norm([for (final c in four) p[i][c] * four.fold(0.0, (a, b) => a + fw[i - 1][b] * stageSteps[b][c])]));
  }
  final out = List.filled(size, Stage.awake);
  var bw = [1.0, 1.0, 1.0, 1.0];
  for (var i = size - 1; i >= 0; i--) {
    if (up[i] == 0) out[i] = [Stage.light, Stage.deep, Stage.rem].reduce((a, b) => fw[i][b.index] * bw[b.index] > fw[i][a.index] * bw[a.index] ? b : a);
    bw = norm([for (final b in four) four.fold(0.0, (a, c) => a + stageSteps[b][c] * p[i][c] * bw[c])]);
  }
  return out;
}
