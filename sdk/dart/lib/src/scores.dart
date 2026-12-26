import 'dart:math' as math;

import 'protocol.dart';

// Three daily scores, 0 to 100. Same formulas as the Python and JavaScript SDKs. The weights are our own choice and untested.

(double, double) _spread(List<double> v, double floor) {
  final m = v.reduce((a, b) => a + b) / v.length;
  return (m, math.max(floor, math.sqrt(v.fold(0.0, (a, x) => a + (x - m) * (x - m)) / v.length)));
}

class ReadyScore {
  const ReadyScore(this.score, {required this.start, required this.variability, required this.restingHeart, required this.sleep});
  final int score;
  final double start, variability, restingHeart, sleep;
}

/// How rested you look against your own last nights. null until there are 7 nights.
ReadyScore? ready({
  required double hrv,
  required List<double> hrvNights,
  required double rest,
  required List<double> restNights,
  required int asleep,
  required int need,
}) {
  if (hrvNights.length < 7 || restNights.length < 7 || hrv <= 0 || hrvNights.any((x) => x <= 0)) return null;
  final (m, s) = _spread([for (final x in hrvNights) math.log(x)], 0.08);
  final (r, q) = _spread(restNights, 1.5);
  final v = 14 * ((math.log(hrv) - m) / s).clamp(-2.0, 2.0), h = -8 * ((rest - r) / q).clamp(-2.0, 2.0), z = 40 * (math.min(1.0, asleep / need) - 0.9);
  return ReadyScore((60 + v + h + z).clamp(0.0, 100.0).round(), start: 60, variability: v, restingHeart: h, sleep: z);
}

/// Minutes at 50-60, 60-70, 70-80, 80-90 and 90-100% of the highest heart rate.
List<int> zones(Iterable<double> bpm, double highest) {
  final z = [0, 0, 0, 0, 0];
  for (final b in bpm) {
    if (b >= 0.5 * highest) z[math.min(4, ((b / highest - 0.5) * 10 + 1e-9).floor())]++;
  }
  return z;
}

/// Zone minutes weighted 1 to 5, then bent so 100 is never quite reached.
int effort(List<int> zones) {
  var points = 0;
  for (var i = 0; i < zones.length; i++) {
    points += (i + 1) * zones[i];
  }
  return (100 * (1 - math.exp(-points / 180))).round();
}

/// 80 points for length, 20 for how much of the time in bed was asleep.
int? sleepScore({required int asleep, required int need, required int inBed}) =>
    inBed == 0 ? null : (80 * math.min(1.0, asleep / need) + 20 * math.min(1.0, asleep / inBed)).round();

class Night {
  const Night({required this.start, required this.end, required this.asleep, required this.inBed, this.hrv, this.rest});

  /// Unix seconds
  final int start, end;

  /// minutes
  final int asleep, inBed;

  /// ms, middle of the good minutes
  final int? hrv;

  /// bpm, lowest average of 5 minutes in a row
  final double? rest;
}

/// Splits a log where the time does not go on: the band has started again, or its clock was set back. How the parts lie to each other is not known.
List<List<LogRecord>> stretches(List<LogRecord> log) {
  final out = <List<LogRecord>>[];
  for (final r in log) {
    if (out.isEmpty || r.time < out.last.last.time) out.add([]);
    out.last.add(r);
  }
  return out;
}

/// The longest sleep in the minute log (oldest first), or null below one hour. Same rules as night() in the Python SDK:
/// the 5 still minutes before the flag are added back, pauses under an hour belong to the night, lying still but awake counts as asleep.
/// A night never reaches over a restart of the band, see [stretches]. A start below 1700000000 is seconds since the band started: nobody had told it the time.
Night? night(List<LogRecord> log, {int delay = 5, int gap = 60}) {
  var rec = const <LogRecord>[], best = <int>[];
  for (final part in stretches(log)) {
    final keep = List.filled(part.length, false);
    for (var i = 0; i < part.length; i++) {
      if (part[i].flags & Flag.asleep == 0) continue;
      for (var k = i; k >= 0 && part[i].time - part[k].time <= 60 * delay + 30; k--) {
        keep[k] = true;
      }
    }
    var now = <int>[];
    for (var i = 0; i < part.length; i++) {
      if (!keep[i]) continue;
      if (now.isNotEmpty && part[i].time - part[now.last].time > 60 * gap) now = [];
      now.add(i);
      if (now.length > best.length) (rec, best) = (part, now);
    }
  }
  if (best.length < 60) return null;
  final hrv = [
    for (final i in best)
      if (rec[i].rmssdMs > 0) rec[i].rmssdMs,
  ]..sort();
  double? rest;
  for (var k = 4; k < best.length; k++) {
    final q = best.sublist(k - 4, k + 1);
    if (q.any((i) => rec[i].hrX10 == 0) || rec[q[4]].time - rec[q[0]].time >= 330) continue;
    final m = q.fold(0, (a, i) => a + rec[i].hrX10) / 50;
    if (rest == null || m < rest) rest = m;
  }
  return Night(
    start: rec[best.first].time,
    end: rec[best.last].time + 60,
    asleep: best.length,
    inBed: ((rec[best.last].time - rec[best.first].time) / 60).round() + 1,
    hrv: hrv.isEmpty ? null : hrv[hrv.length >> 1],
    rest: rest == null ? null : (rest * 10).round() / 10,
  );
}

/// Beats a minute in an ECG recording (microvolts, 250 a second), or null when the beats are not clear enough. Counts beats only; it says nothing about rhythm.
/// null in [uv] is a sample that was lost: no beat is looked for in a gap, and no time between beats is measured across one.
int? ecgRate(List<int?> uv, {int hz = 250}) {
  // steepness over 16 ms, summed over 80 ms: tall for the sharp main peak, small for slow waves and drift
  final n = uv.length, k = hz ~/ 60, w = hz * 2 ~/ 25, parts = <(int, int)>[];
  for (var i = 0; i < n; i++) {
    if (uv[i] == null) continue;
    if (i > 0 && uv[i - 1] != null) {
      parts.last = (parts.last.$1, i + 1);
    } else {
      parts.add((i, i + 1));
    }
  }
  if (parts.fold(0, (a, p) => a + p.$2 - p.$1) < hz * 4) return null;
  final e = List.filled(n, 0.0), sum = List.filled(n + 1, 0.0);
  for (final (from, to) in parts) {
    for (var i = from; i < to; i++) {
      final d = i < from + k ? 0.0 : (uv[i]! - uv[i - k]!).toDouble();
      sum[i + 1] = sum[i] + d * d;
    }
    for (var i = from; i < to; i++) {
      e[i] = sum[math.min(to, i + w)] - sum[i];
    }
  }
  final tops = [
    for (var i = 0; i + hz * 2 <= n; i += hz * 2)
      if (uv.sublist(i, i + hz * 2).where((x) => x == null).length <= hz) e.sublist(i, i + hz * 2).reduce(math.max),
  ]..sort();
  if (tops.isEmpty) return null;
  final limit = tops[tops.length ~/ 2] * 0.3;
  if (limit < 2500) return null;
  final gaps = <int>[];
  var count = 0;
  for (final (from, to) in parts) {
    final beats = <int>[];
    // next to a gap a beat may be cut in two
    for (var i = math.max(1, from == 0 ? 0 : from + k), end = to == n ? n - 1 : to - w; i < end; i++) {
      if (e[i] < limit || e[i] < e[i - 1] || e[i] <= e[i + 1]) continue;
      if (beats.isEmpty || i - beats.last > hz ~/ 4) {
        beats.add(i);
      } else if (e[i] > e[beats.last]) {
        beats.last = i;
      }
    }
    count += beats.length;
    gaps.addAll([for (var i = 1; i < beats.length; i++) beats[i] - beats[i - 1]]);
  }
  if (count < 4 || gaps.length < 3) return null;
  final sorted = [...gaps]..sort(), middle = sorted[sorted.length ~/ 2];
  // unclear when a third of the gaps are far from the middle one, or a beat longer than 3 s is missing
  if (gaps.where((g) => (g - middle).abs() > middle * 0.25).length > gaps.length / 3 || sorted.last > hz * 3) return null;
  final rate = (60 * hz / middle).round();
  return rate < 25 || rate > 230 ? null : rate;
}
