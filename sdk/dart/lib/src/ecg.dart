import 'dart:math' as math;

/// An ECG with the mains hum taken out.
class CleanEcg {
  const CleanEcg(this.microvolts, this.mainsHz, this.humUv);
  final List<int> microvolts;

  /// 50 or 60, or null: no clear hum, nothing changed
  final int? mainsHz;

  /// height of the hum in microvolts, zero to top
  final double humUv;
}

/// Takes mains hum (50 or 60 Hz) out of a recording in microvolts. The band always sends the untouched signal; use this on a copy.
///
/// The hum is a steady wave, a heartbeat is not. So its size and phase are measured between the beats, over about a second around
/// every sample, and that wave is taken away. A common notch filter would ring after every sharp spike. A recording without clear hum
/// comes back exactly as it was. The same arithmetic as `loop0/ecg.py`. Tried on made-up signals only.
///
/// [lost] tells which samples never arrived, see [EcgSamples.missing]: they keep their place in time, say nothing about the hum and are not changed.
CleanEcg removeHum(List<int> uv, {int hz = 250, bool Function(int i)? lost}) {
  final n = uv.length, ok = [for (var i = 0; i < n; i++) lost == null || !lost(i)];
  if (ok.where((x) => x).length < 2 * hz) return CleanEcg(uv, null, 0);
  final use = [for (var i = 0; i < n; i++) ok[i] && (i == 0 || ok[i - 1]) && (i == n - 1 || ok[i + 1])];
  // drift and slow waves go, hum stays
  final d = [for (var i = 0; i < n; i++) i == 0 || i == n - 1 || !use[i] ? 0.0 : (uv[i + 1] - 2 * uv[i] + uv[i - 1]).toDouble()];
  _Fit least(Iterable<_Fit> all) => all.reduce((a, b) => b.left < a.left ? b : a);
  final rough = least([
    for (final c in [50, 60])
      for (var s = -4; s <= 4; s++) _Fit(d, use, c + s / 4, hz, 2),
  ]);
  final best = least([for (var s = -2; s <= 2; s++) _Fit(d, use, rough.f + s / 20, hz, 3)]);
  final g = 2 - 2 * math.cos(2 * math.pi * best.f / hz),
      z = [
        for (var i = 0; i < n; i++)
          if (ok[i]) best.size[i],
      ]..sort(),
      top = z[z.length * 4 ~/ 5];
  final part = [
    for (final x in z)
      if (x > top / 2) x,
  ];
  final a = part.isEmpty ? 0.0 : part[part.length ~/ 2] / g; // hum may come and go: its size where it is there
  if (a < 8 || a < 0.3 * best.left / 2.45) return CleanEcg(uv, null, a); // 2.45: what the second difference makes of plain noise
  return CleanEcg([for (var i = 0; i < n; i++) ok[i] ? (uv[i] + best.wave[i] / g).round() : uv[i]], best.f < 55 ? 50 : 60, a);
}

/// The wave of frequency [f] that fits [d] best around every sample, leaving the beats out.
class _Fit {
  _Fit(List<double> d, List<bool> known, this.f, int hz, int rounds) : wave = List.filled(d.length, 0), size = List.filled(d.length, 0) {
    final n = d.length, k = 2 * math.pi * f / hz, half = hz ~/ 2;
    final co = [for (var i = 0; i < n; i++) math.cos(k * i)], si = [for (var i = 0; i < n; i++) math.sin(k * i)];
    var use = known;
    final rest = List.filled(n, 0.0);
    for (var round = 0; round < rounds; round++) {
      var cc = 0.0, cs = 0.0, ss = 0.0, dc = 0.0, ds = 0.0, a = 0, b = 0;
      void add(int j, int sign) {
        if (!use[j]) return;
        cc += sign * co[j] * co[j];
        cs += sign * co[j] * si[j];
        ss += sign * si[j] * si[j];
        dc += sign * d[j] * co[j];
        ds += sign * d[j] * si[j];
      }

      for (var i = 0; i < n; i++) {
        while (b < n && b <= i + half) {
          add(b++, 1);
        }
        while (a < i - half) {
          add(a++, -1);
        }
        final det = cc * ss - cs * cs;
        final p = det > 25 ? (dc * ss - ds * cs) / det : 0.0, q = det > 25 ? (ds * cc - dc * cs) / det : 0.0;
        wave[i] = p * co[i] + q * si[i];
        size[i] = math.sqrt(p * p + q * q);
        rest[i] = d[i] - wave[i];
      }
      // a beat, and 4 samples on both sides of it, says nothing about the hum
      final sorted = [
        for (var i = 0; i < n; i++)
          if (known[i]) rest[i].abs(),
      ]..sort();
      final limit = 4.5 * sorted[sorted.length ~/ 2] + 1;
      use = [...known];
      for (var i = 0; i < n; i++) {
        if (known[i] && rest[i].abs() > limit) use.fillRange(math.max(0, i - 4), math.min(n, i + 5), false);
      }
    }
    var sum = 0.0, count = 0;
    for (var i = 0; i < n; i++) {
      if (!use[i]) continue;
      sum += rest[i] * rest[i];
      count++;
    }
    left = count == 0 ? double.infinity : math.sqrt(sum / count);
  }
  final double f;
  final List<double> wave, size;
  late final double left;
}
