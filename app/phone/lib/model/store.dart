import 'dart:convert';
import 'dart:io';
import 'dart:math' as math;
import 'dart:typed_data';

import 'package:loop0/loop0.dart';

import 'history.dart';

enum Wrist { left, right }

/// The band measures its wrist minus the finger. An ECG is drawn as left arm minus right arm, so a band on the right wrist sends it upside down.
/// null is a sample that never reached the phone.
List<int?> upright(List<int?> uv, Wrist? w) => w == Wrist.right ? [for (final v in uv) v == null ? null : -v] : uv;

CleanEcg _clean(List<int?> uv) => removeHum([for (final v in uv) v ?? 0], lost: (i) => uv[i] == null);

/// Without mains hum. A gap stays a gap.
List<int?> withoutHum(List<int?> uv) => _open(_clean(uv).microvolts, uv);
List<int?> _open(List<int> clean, List<int?> uv) => [for (var i = 0; i < uv.length; i++) uv[i] == null ? null : clean[i]];

class EcgRecording {
  EcgRecording({required this.time, required this.bpm, required this.microvolts, required this.simulated, this.wrist, this.zone});
  final int time;
  final int? bpm;

  /// as the band sent it, never changed, 250 a second. null: lost on the way to the phone. The gap keeps its place in time.
  final List<int?> microvolts;
  final bool simulated;

  /// minutes east of UTC where it was recorded; null in files from before this was kept
  final int? zone;

  /// the time on the clock there and then
  DateTime get when => zone == null ? at(time) : wallTime(time, zone!);

  /// seconds that never reached the phone
  late final double lost = microvolts.where((v) => v == null).length / 250;

  /// the one that wore the band; null: not known
  final Wrist? wrist;

  /// without the hum of mains cables, still the way round the band sent it
  late final CleanEcg clean = _clean(microvolts);
  late final List<int?> cleanOpen = _open(clean.microvolts, microvolts);

  /// for the eye: without hum and the right way up
  late final List<int?> shown = upright(cleanOpen, wrist);
  double get seconds => microvolts.length / 250;
}

/// A clock that was put right: the band's minutes up to number [end] were written while its clock said [band] or less, and it was [shift] seconds off.
/// The band writes one minute every 60 s and numbers them without a break, so the number tells which minutes were written on that clock.
class ClockFix {
  const ClockFix({required this.end, required this.band, required this.shift});
  final int end, band, shift;

  static const int told = 1700000000;

  int _expected(int index) => band - 30 - 60 * (end - 1 - index);

  /// true for a minute written on the wrong clock. One that was moved already is no longer near the old time, so nothing moves twice.
  bool covers(LogRecord r) {
    if (r.index > end + 1) return false; // +1: a minute that was written between the question and the answer
    final t = _expected(r.index), off = r.time - t;
    // a clock that nobody has set counts from the start of the band: what lies before that is from an earlier run and has no date
    if (band < told) return t >= 30 && off >= -600 && off <= 45;
    return off.abs() <= 600 && off.abs() <= (off - shift).abs();
  }

  LogRecord apply(LogRecord r) => !covers(r)
      ? r
      : LogRecord(
          index: r.index,
          time: r.time + shift,
          hrX10: r.hrX10,
          rmssdMs: r.rmssdMs,
          tempC100: r.tempC100,
          steps: r.steps,
          confidence: r.confidence,
          flags: r.flags,
        );

  List<int> pack() => [end, band, shift];
  static ClockFix unpack(List<Object?> v) => ClockFix(end: v[0]! as int, band: v[1]! as int, shift: v[2]! as int);
}

/// Everything the app keeps, as plain files in one folder on the phone.
class Store {
  Store(this.folder, {int Function(int unix)? zone}) : _zone = zone ?? phoneZone;
  final Directory folder;

  /// minutes east of UTC that the phone uses for a time
  final int Function(int unix) _zone;

  /// The screens look back 14 nights from each of the last 7 days. Older minutes stay in the file.
  static const int daysInMemory = 45;

  List<LogRecord> minutes = [];
  List<EcgRecording> ecgs = [];
  Map<String, Object?> settings = {};

  /// (from, minutes east of UTC): where the person was. Kept with the minutes, so a journey does not move the nights before it.
  List<(int, int)> zones = [];

  /// Goes up when everything is deleted: work that was under way then writes nothing any more.
  int _life = 0;

  File get _minutes => File('${folder.path}/minutes.bin');
  File get _zones => File('${folder.path}/zones.json');

  /// minutes with a time that cannot be right, set aside and never shown
  File get _undated => File('${folder.path}/undated.bin');
  File get _settings => File('${folder.path}/settings.json');
  Directory get _ecg => Directory('${folder.path}/ecg');

  Future<void> load() async {
    await _ecg.create(recursive: true);
    if (await _settings.exists()) {
      try {
        settings = (jsonDecode(await _settings.readAsString()) as Map).cast<String, Object?>();
      } catch (_) {
        settings = {};
      }
    }
    minutes = await _read(daysInMemory * 1440);
    zones = [];
    if (await _zones.exists()) {
      try {
        zones = [for (final z in jsonDecode(await _zones.readAsString()) as List) ((z as List)[0] as int, z[1] as int)];
      } catch (_) {}
    }
    if (zones.isEmpty && minutes.isNotEmpty) {
      // from before the zone was kept: take the one the phone is in now, and hold on to it
      zones = _segments(await _read(null), _zone);
      await _write(_zones, _zonesJson());
    }
    ecgs = [];
    await for (final f in _ecg.list()) {
      if (f is! File || !f.path.endsWith('.json')) continue;
      try {
        final j = (jsonDecode(await f.readAsString()) as Map).cast<String, Object?>();
        ecgs.add(
          EcgRecording(
            time: j['time']! as int,
            bpm: j['bpm'] as int?,
            microvolts: (j['microvolts']! as List).cast<int?>(),
            zone: j['zone'] as int?,
            simulated: j['simulated'] == true,
            wrist: Wrist.values.asNameMap()[j['wrist']],
          ),
        );
      } catch (_) {} // a damaged recording is left out, not deleted
    }
    ecgs.sort((a, b) => b.time.compareTo(a.time));
  }

  Future<List<LogRecord>> allMinutes() => _read(null);

  Future<List<LogRecord>> _read(int? newest) async {
    if (!await _minutes.exists()) return [];
    final f = await _minutes.open(mode: FileMode.append), length = await f.length(), whole = length - length % LogRecord.size;
    try {
      if (whole != length) await f.truncate(whole); // the app was stopped in the middle of a write
      final from = newest == null ? 0 : math.max(0, whole - newest * LogRecord.size);
      await f.setPosition(from);
      final b = await f.read(whole - from);
      return [for (var i = 0; i < b.length; i += LogRecord.size) LogRecord.unpack(Uint8List.sublistView(b, i))];
    } finally {
      await f.close();
    }
  }

  /// Minutes east of UTC at [unix], as it was there and then.
  int zoneAt(int unix) {
    if (zones.isEmpty) return _zone(unix);
    var a = 0, b = zones.length;
    while (a < b) {
      final m = (a + b) >> 1;
      zones[m].$1 <= unix ? a = m + 1 : b = m;
    }
    return zones[math.max(0, a - 1)].$2;
  }

  static List<(int, int)> _segments(Iterable<LogRecord> all, int Function(int unix) zone) {
    final out = <(int, int)>[];
    for (final r in all) {
      final z = zone(r.time);
      if (out.isEmpty || out.last.$2 != z) out.add((r.time, z));
    }
    return out;
  }

  List<int> _zonesJson() => utf8.encode(
    jsonEncode([
      for (final (t, z) in zones) [t, z],
    ]),
  );

  static Future<void> _write(File f, List<int> bytes) async {
    final t = File('${f.path}.new');
    await t.writeAsBytes(bytes, flush: true);
    await t.rename(f.path);
  }

  static Uint8List _packed(Iterable<LogRecord> r) {
    final out = BytesBuilder(copy: false);
    for (final x in r) {
      out.add(x.pack());
    }
    return out.takeBytes();
  }

  void _remember(List<LogRecord> all) => minutes = all.length > daysInMemory * 1440 * 1.2 ? all.sublist(all.length - daysInMemory * 1440) : all;

  /// Writes the whole file again, in order of time.
  Future<void> _replace(List<LogRecord> all, int Function(int unix) zone) async {
    all.sort((a, b) => a.time != b.time ? a.time.compareTo(b.time) : a.index.compareTo(b.index));
    zones = _segments(all, zone);
    await _write(_zones, _zonesJson());
    await _write(_minutes, _packed(all));
    _remember(all);
  }

  static int _place(List<LogRecord> r, int time) {
    var a = 0, b = r.length;
    while (a < b) {
      final m = (a + b) >> 1;
      r[m].time < time ? a = m + 1 : b = m;
    }
    return a;
  }

  /// The latest a minute may be: the band's clock is checked before a download, and may be ten minutes off.
  static const int slack = 600;

  List<ClockFix> get fixes => [for (final f in settings['fixes'] as List? ?? const []) ClockFix.unpack(f as List)];

  /// Keeps the minutes the phone does not have yet. [undated] counts the ones that cannot be placed: written before anybody told the band the time in that
  /// run, or with a time that has not come yet. Whoever calls this must tell the person.
  Future<({int kept, int undated})> add(List<LogRecord> records, {required int now}) {
    final life = _life;
    return _inTurn(() async {
      var undated = 0;
      if (life != _life) return (kept: 0, undated: 0);
      final fix = fixes, fresh = <LogRecord>[];
      var last = minutes.lastOrNull;
      List<LogRecord>? all;
      for (final raw in records) {
        final r = fix.fold(raw, (r, f) => f.apply(r));
        if (r.time < ClockFix.told || r.time > now + slack) {
          undated++;
        } else if (last == null || r.time > last.time) {
          fresh.add(last = r);
        } else {
          // not newer than what we have: the clock was put back a little, another band, or a minute that is here already
          all ??= await _read(null);
          final n = _place(all, r.time), near = [if (n > 0) all[n - 1], if (n < all.length) all[n]];
          if (fresh.any((x) => x.time == r.time) || near.any((x) => x.time == r.time)) {
            if (r.index > last.index && last.time - r.time <= slack) undated++;
          } else if (r.index > last.index && last.time - r.time <= slack) {
            fresh.add(r);
          } else if (near.every((x) => (x.time - r.time).abs() >= 30)) {
            fresh.add(r); // the phone has nothing for this minute
          }
        }
      }
      if (fresh.isEmpty) return (kept: 0, undated: undated);
      if (all != null) {
        final split = {for (final r in fresh) r.time: _zone(r.time)};
        await _replace([...all, ...fresh], (t) => split[t] ?? zoneAt(t));
      } else {
        final more = _segments(fresh, _zone);
        if (zones.isNotEmpty && zones.last.$2 == more.first.$2) more.removeAt(0);
        if (more.isNotEmpty) {
          zones = [...zones, ...more];
          await _write(_zones, _zonesJson());
        }
        await _minutes.writeAsBytes(_packed(fresh), mode: FileMode.append, flush: true);
        _remember([...minutes, ...fresh]);
      }
      return (kept: fresh.length, undated: undated);
    });
  }

  /// Moves the minutes that are here already and were written on a wrong clock. Safe to call twice.
  Future<void> applyFixes() {
    final life = _life;
    return _inTurn(() async {
      final fix = fixes;
      if (life != _life || !minutes.any((r) => fix.any((f) => f.covers(r)))) return;
      final moved = <int>{}, all = <LogRecord>[];
      for (final r in await _read(null)) {
        final n = fix.fold(r, (r, f) => f.apply(r));
        if (n.time != r.time) moved.add(n.time);
        all.add(n);
      }
      await _replace(all, (t) => moved.contains(t) ? _zone(t) : zoneAt(t));
    });
  }

  /// Takes minutes after [latest] out of the days: the phone was wrong when it dated them, and they would hide every new one. They stay in a file of their own.
  Future<int> setAside(int latest) {
    final life = _life;
    return _inTurn(() async {
      if (life != _life || minutes.isEmpty || minutes.last.time <= latest) return 0;
      final all = await _read(null), n = _place(all, latest + 1);
      await _undated.writeAsBytes(_packed(all.skip(n)), mode: FileMode.append, flush: true);
      await _replace(all.sublist(0, n), zoneAt);
      return all.length - n;
    });
  }

  /// Writes go one after the other: two at once would share the same temporary file.
  Future<void> _last = Future.value();
  Future<void> get idle => _last;
  Future<T> _inTurn<T>(Future<T> Function() job) {
    final r = _last.then((_) => job());
    _last = r.then((_) {}, onError: (Object _) {});
    return r;
  }

  Future<void> set(Map<String, Object?> changes) {
    settings = {...settings, ...changes};
    return _saveIfSame(() => _write(_settings, utf8.encode(jsonEncode(settings))));
  }

  Future<void> _saveIfSame(Future<void> Function() job) {
    final life = _life;
    return _inTurn(() async => life == _life ? await job() : null);
  }

  Future<void> addEcg(EcgRecording e) async {
    ecgs = [e, ...ecgs];
    await _writeEcg(e);
  }

  Future<void> _writeEcg(EcgRecording e) => _saveIfSame(
    () => _write(
      File('${_ecg.path}/${e.time}.json'),
      utf8.encode(
        jsonEncode({
          'time': e.time,
          'zone': ?e.zone,
          'bpm': e.bpm,
          'simulated': e.simulated,
          'hz': 250,
          if (e.wrist != null) 'wrist': e.wrist!.name,
          'microvolts': e.microvolts,
        }),
      ),
    ),
  );

  /// The same recording with another wrist noted. The signal stays as it is.
  Future<EcgRecording> setEcgWrist(EcgRecording e, Wrist w) async {
    final n = EcgRecording(time: e.time, bpm: e.bpm, microvolts: e.microvolts, simulated: e.simulated, wrist: w, zone: e.zone);
    ecgs = [for (final x in ecgs) x.time == e.time ? n : x];
    await _writeEcg(n);
    return n;
  }

  Future<void> deleteEcg(EcgRecording e) async {
    ecgs = [
      for (final x in ecgs)
        if (x.time != e.time) x,
    ];
    await _inTurn(() async {
      final f = File('${_ecg.path}/${e.time}.json');
      if (await f.exists()) await f.delete();
    });
  }

  /// Deletes every minute, recording and setting on this phone.
  Future<void> deleteAll() {
    _life++;
    void forget() {
      minutes = [];
      ecgs = [];
      settings = {};
      zones = [];
    }

    forget();
    return _inTurn(() async {
      forget(); // a job that was in the middle of its work may have put something back
      if (await folder.exists()) await folder.delete(recursive: true);
      await _ecg.create(recursive: true);
    });
  }
}
