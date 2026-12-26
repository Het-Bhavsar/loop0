import 'dart:convert';
import 'dart:io';
import 'dart:math' as math;

import 'package:loop0/loop0.dart';
import 'package:test/test.dart';

void main() {
  test('hum filter gives the same as Python', () {
    final j = jsonDecode(File('../ecg_hum.json').readAsStringSync()) as Map<String, Object?>, want = (j['clean']! as List).cast<int>();
    final c = removeHum((j['hum']! as List).cast<int>());
    expect(c.mainsHz, j['mains_hz']);
    expect(c.humUv, closeTo(j['hum_uv']! as double, .01));
    for (var i = 0; i < want.length; i++) {
      expect(c.microvolts[i], closeTo(want[i], 1), reason: 'sample $i');
    }
    final [from as int, to as int] = j['gap']! as List;
    final other = (j['gap_clean']! as List).cast<int?>();
    final g = removeHum([for (final (i, v) in (j['hum']! as List).cast<int>().indexed) i >= from && i < to ? 0 : v], lost: (i) => i >= from && i < to);
    for (var i = 0; i < other.length; i++) {
      expect(g.microvolts[i], other[i] == null ? 0 : closeTo(other[i]!, 1), reason: 'sample $i, with a gap');
    }
  });

  test('no beat is measured across a gap', () {
    // one sharp beat a second. Lost blocks used to be joined together, which gave 69 a minute
    final beats = [for (var i = 0; i < 7500; i++) (1000 * math.exp(-0.5 * math.pow((i % 250 - 125) / 4, 2))).round()];
    int? rate(bool Function(int block) lost) => ecgRate([for (final (i, v) in beats.indexed) lost(i ~/ 32) ? null : v]);
    expect(rate((b) => false), 60);
    expect(rate((b) => b % 12 == 11), 60);
    expect(rate((b) => b > 40 && b < 120), 60);
    expect(rate((b) => b % 8 == 0 || b % 8 == 4), isNull, reason: 'no two beats in a row are left');
    expect(rate((b) => true), isNull);
  });

  test('counts beats through strong hum, and leaves a clean recording alone', () {
    List<int> wave(double hum) => [
      for (var i = 0; i < 7500; i++)
        () {
          final s = (i / 250) % (60 / 62);
          double g(double c, double w, double h) => h * math.exp(-0.5 * math.pow((s - c) / w, 2));
          return (1000 * (g(.1, .02, .12) + g(.2, .01, 1) + g(.42, .045, .28)) + hum * math.sin(2 * math.pi * 50.2 * i / 250)).round();
        }(),
    ];
    final clean = wave(0), t = Stopwatch()..start(), c = removeHum(wave(600));
    expect(t.elapsedMilliseconds, lessThan(1500));
    expect(c.mainsHz, 50);
    expect(ecgRate(c.microvolts), 62);
    final same = removeHum(clean);
    expect((same.mainsHz, same.microvolts), (null, clean));
    expect(removeHum(const []).microvolts, isEmpty);
  });
}
