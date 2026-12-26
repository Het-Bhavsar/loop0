import 'dart:convert';
import 'dart:io';

import 'package:loop0/loop0.dart';
import 'package:test/test.dart';

import 'simulated_band.dart';

void main() {
  final j = jsonDecode(File('../sleep_stages.json').readAsStringSync()) as Map;
  List<LogRecord> log({int without = 0}) => [
    for (final (i, r) in [for (final x in j['log'] as List) (x as List).cast<int>()].indexed)
      LogRecord(index: i, time: r[0], hrX10: without > 0 && i % without == 0 ? 0 : r[1], rmssdMs: 0, tempC100: 3300, steps: 0, confidence: 90, flags: r[2]),
  ];
  test('the same stages as the Python SDK', () {
    final r = log(), n = night(r)!, s = stages(r, n)!;
    expect([for (final x in s) x.index], j['stages']);
    expect(s.length, n.inBed);
    expect(s.where((x) => x != Stage.awake).length, closeTo(n.asleep, 1));
  });
  test('a night measured by the band code, downloaded, gives the same stages', () async {
    final e = j['band_night'] as Map, now = e['now'] as int;
    final b = Band(SimulatedBand(['20', '0', '0', '$now', '2', '0'], {'LOOP0_NIGHT': '1'}));
    await b.connect();
    final r = [
      for (final x in await b.sync())
        if (x.time >= now - 86400) x,
    ];
    await b.close();
    final n = night(r)!;
    expect(n.start, e['start']);
    expect([for (final x in stages(r, n)!) x.index], e['stages']);
  });
  test('no estimate when half of the pulse is missing', () {
    final r = log(without: 2);
    expect(stages(r, night(r)!), isNull);
  });
}
