import 'dart:convert';
import 'dart:io';
import 'dart:math' as math;
import 'dart:typed_data';

import 'package:loop0/loop0.dart';
import 'package:flutter/services.dart' show MissingPluginException;
import 'package:path_provider/path_provider.dart';
import 'package:share_plus/share_plus.dart';

import 'store.dart';

Uint8List utf8Bytes(String s) => utf8.encode(s);

/// Hands files to the phone's share sheet. A test puts its own function here.
Future<void> Function(Map<String, Uint8List> files) shareFiles = _share;

/// Where files wait for the share sheet. A test puts its own folder here.
Future<Directory> Function() exportFolder = () async => Directory('${(await getTemporaryDirectory()).path}/export');

/// On Android the share library puts a copy of its own here for the app that receives the file.
Future<Directory> Function() copiesFolder = () async => Directory('${(await getTemporaryDirectory()).path}/share_plus');

/// Exported files are health data too: they go before the next export, when the app starts, and with "Delete everything".
Future<void> clearExports() async {
  for (final folder in [exportFolder, copiesFolder]) {
    try {
      final d = await folder();
      if (await d.exists()) await d.delete(recursive: true);
    } on MissingPluginException catch (_) {
      // a unit test without a phone around it
    }
  }
}

Future<void> _share(Map<String, Uint8List> files) async {
  await clearExports();
  final d = await exportFolder();
  await d.create(recursive: true);
  for (final e in files.entries) {
    await File('${d.path}/${e.key}').writeAsBytes(e.value);
  }
  await SharePlus.instance.share(ShareParams(files: [for (final n in files.keys) XFile('${d.path}/$n')]));
}

/// 0.128 → 0.13 s, 2.3 → 2.3 s
String seconds(double s) => '${s.toStringAsFixed(s < 1 ? 2 : 1)} s';

String _iso(int unix) => DateTime.fromMillisecondsSinceEpoch(unix * 1000, isUtc: true).toIso8601String().replaceFirst('.000', '');

String minutesCsv(List<LogRecord> r) {
  final b = StringBuffer('time_utc,heart_rate_bpm,rmssd_ms,skin_temperature_c,steps,confidence_percent,worn,moving,asleep,simulated\n');
  for (final m in r) {
    int f(int bit) => m.flags & bit != 0 ? 1 : 0;
    b.writeln(
      '${_iso(m.time)},${m.hrX10 == 0 ? '' : m.hrX10 / 10},${m.rmssdMs == 0 ? '' : m.rmssdMs},${m.tempC100 == 0 ? '' : m.tempC100 / 100},${m.steps},'
      '${m.confidence},${f(Flag.worn)},${f(Flag.moving)},${f(Flag.asleep)},${f(Flag.simulated)}',
    );
  }
  return b.toString();
}

/// Raw signals as three tables: light, motion and ECG.
Map<String, String> rawCsv(List<RawSignals> pages) {
  final light = StringBuffer('unix_s,light_counts\n'), motion = StringBuffer('unix_s,x_g,y_g,z_g\n'), ecg = StringBuffer('unix_s,microvolts\n');
  final tone = StringBuffer('unix_s,red_counts,infrared_counts\n');
  var ecgs = 0, tones = 0;
  for (final p in pages) {
    for (final (t, v) in p.ppg) {
      light.writeln('${t.toStringAsFixed(3)},$v');
    }
    for (final (t, x, y, z) in p.acc) {
      motion.writeln('${t.toStringAsFixed(3)},${x.toStringAsFixed(4)},${y.toStringAsFixed(4)},${z.toStringAsFixed(4)}');
    }
    for (final (t, v) in p.ecg) {
      ecg.writeln('${t.toStringAsFixed(3)},$v');
      ecgs++;
    }
  }
  for (final p in pages) {
    for (final (t, r, i) in p.redIr) {
      tone.writeln('${t.toStringAsFixed(3)},$r,$i');
      tones++;
    }
  }
  return {'light.csv': '$light', 'motion.csv': '$motion', if (ecgs > 0) 'ecg.csv': '$ecg', if (tones > 0) 'red_infrared.csv': '$tone'};
}

/// An empty place is a sample that never reached the phone.
String ecgCsv(EcgRecording e) {
  final b = StringBuffer('seconds,microvolts,microvolts_without_hum,wrist\n'), clean = e.cleanOpen;
  for (var i = 0; i < e.microvolts.length; i++) {
    b.writeln('${(i / 250).toStringAsFixed(3)},${e.microvolts[i] ?? ''},${clean[i] ?? ''},${e.wrist?.name ?? ''}');
  }
  return b.toString();
}

/// The recording on paper: 25 mm a second, 10 mm a millivolt, ten seconds a line, on one A4 page.
Uint8List ecgPdf(EcgRecording e) {
  const mm = 72 / 25.4, w = 297.0, h = 210.0, left = 23.0, rows = 3, rowHeight = 45.0, top = 42.0;
  final trace = e.shown, hum = e.clean.mainsHz, c = StringBuffer(), t = e.when;
  String two(int n) => n.toString().padLeft(2, '0');
  String p(double x, double y) => '${(x * mm).toStringAsFixed(2)} ${((h - y) * mm).toStringAsFixed(2)}';
  void line(double x0, double y0, double x1, double y1) => c.writeln('${p(x0, y0)} m ${p(x1, y1)} l');
  void text(double x, double y, double size, String s, {bool bold = false}) =>
      c.writeln('BT /${bold ? 'B' : 'F'} $size Tf ${p(x, y)} Td (${s.replaceAllMapped(RegExp(r'[\\()]'), (m) => '\\${m[0]}')}) Tj ET');
  for (final (step, width, colour) in [(1, 0.15, '0.88 0.93 0.91'), (5, 0.35, '0.68 0.80 0.75')]) {
    c.writeln('$colour RG $width w');
    for (var x = 0; x <= 250; x += step) {
      line(left + x, top, left + x, top + rows * rowHeight);
    }
    for (var y = 0; y <= rows * rowHeight; y += step) {
      line(left, top + y, left + 250, top + y);
    }
    c.writeln('S');
  }
  final sorted = [...trace.nonNulls]..sort(), zero = sorted.isEmpty ? 0 : sorted[sorted.length ~/ 2];
  c.writeln('0.07 0.09 0.10 RG 0.8 w 1 j 1 J');
  for (var r = 0; r < rows; r++) {
    final base = top + r * rowHeight + 28;
    // the step in front of each line is 1 mV high and 0.2 s long
    c.writeln(
      '${p(left - 9, base)} m ${p(left - 7, base)} l ${p(left - 7, base - 10)} l ${p(left - 2, base - 10)} l ${p(left - 2, base)} l ${p(left, base)} l S',
    );
    final s = trace.sublist(math.min(trace.length, r * 2500), math.min(trace.length, (r + 1) * 2500));
    var pen = false;
    for (var i = 0; i < s.length; i++) {
      final v = s[i];
      if (v != null) {
        final y = (base - (v - zero) / 100).clamp(top + r * rowHeight + 1, top + (r + 1) * rowHeight - 1);
        c.write('${p(left + i / 10, y.toDouble())} ${pen ? 'l' : 'm'} ');
      }
      pen = v != null; // nothing is drawn across a gap
    }
    c.writeln('S');
  }
  c.writeln('0.07 0.09 0.10 rg');
  text(left, 18, 16, 'ECG, one lead: wrist to finger', bold: true);
  text(
    left,
    25,
    10.5,
    '${t.year}-${two(t.month)}-${two(t.day)} ${two(t.hour)}:${two(t.minute)}, ${e.seconds.round()} seconds'
    '${e.bpm == null ? '' : ', ${e.bpm} beats a minute'}${e.simulated ? '. MADE-UP SIGNAL, NOT A PERSON' : ''}',
  );
  text(
    left,
    31,
    9,
    '25 mm/s, 10 mm/mV, 250 samples a second${hum == null ? '' : '. $hum Hz mains hum of about ${e.clean.humUv.round()} \u00B5V was taken out by software'}',
  );
  text(left, 36.5, 9, switch (e.wrist) {
    Wrist.left => 'Band on the left wrist, finger of the right hand. Shown as left arm minus right arm, like lead I.',
    Wrist.right => 'Band on the right wrist, finger of the left hand. Turned by software to show left arm minus right arm, like lead I.',
    null => 'It was not noted which wrist wore the band, so the trace may be upside down.',
  });
  if (e.lost > 0) {
    text(left, 183, 9, 'GAPS: ${seconds(e.lost)} of this recording did not reach the phone. The trace is left open there.', bold: true);
  }
  text(left, 188, 9, 'Recorded with a LOOP\u00D8 band, an open research device. It is not a medical device and has not been tested against a clinical ECG.');
  text(left, 193, 9, 'The app does not judge heart rhythm.');

  final body = latin1.encode('$c'), out = BytesBuilder(), offsets = <int>[];
  void put(String s) => out.add(latin1.encode(s));
  void object(String s) {
    offsets.add(out.length);
    put('${offsets.length} 0 obj\n$s\nendobj\n');
  }

  put('%PDF-1.4\n');
  object('<< /Type /Catalog /Pages 2 0 R >>');
  object('<< /Type /Pages /Kids [3 0 R] /Count 1 >>');
  object(
    '<< /Type /Page /Parent 2 0 R /MediaBox [0 0 ${(w * mm).toStringAsFixed(2)} ${(h * mm).toStringAsFixed(2)}] /Contents 6 0 R '
    '/Resources << /Font << /F 4 0 R /B 5 0 R >> >> >>',
  );
  object('<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>');
  object('<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold /Encoding /WinAnsiEncoding >>');
  offsets.add(out.length);
  put('6 0 obj\n<< /Length ${body.length} >>\nstream\n');
  out.add(body);
  put('\nendstream\nendobj\n');
  final xref = out.length;
  put('xref\n0 7\n0000000000 65535 f \n${offsets.map((o) => '${o.toString().padLeft(10, '0')} 00000 n \n').join()}');
  put('trailer\n<< /Size 7 /Root 1 0 R >>\nstartxref\n$xref\n%%EOF\n');
  return out.takeBytes();
}
