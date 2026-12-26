import 'dart:math' as math;

import 'package:loop0/loop0.dart';

/// Seconds since 1970 as local time.
DateTime at(int unix) => DateTime.fromMillisecondsSinceEpoch(unix * 1000);

/// The same for a place [zone] minutes east of UTC. Only its year to second count; it is not meant for arithmetic.
DateTime wallTime(int unix, int zone) => DateTime.fromMillisecondsSinceEpoch((unix + zone * 60) * 1000, isUtc: true);

/// Minutes east of UTC on this phone, now or at another time of the year.
int phoneZone(int unix) => at(unix).timeZoneOffset.inMinutes;
int unixOf(DateTime t) => t.millisecondsSinceEpoch ~/ 1000;
DateTime dayOf(DateTime t) => DateTime(t.year, t.month, t.day);
DateTime addDays(DateTime d, int n) => DateTime(d.year, d.month, d.day + n);

/// What the person can change. Everything else follows from the minutes.
class Goals {
  const Goals({this.need = 465, this.highest = 190, this.steps = 8000});

  /// minutes of sleep needed
  final int need;

  /// highest heart rate, for the intensity steps
  final int highest;

  /// steps a day
  final int steps;
}

/// One value a minute, averaged over five, so a chart shows the shape and not the noise. null where the band was off.
class HeartCurve {
  HeartCurve(this.points);

  /// (seconds since 1970, bpm)
  final List<(int, double?)> points;

  factory HeartCurve.of(List<LogRecord> r) {
    final out = <(int, double?)>[];
    for (var i = 0; i < r.length; i++) {
      if (i > 0 && r[i].time - r[i - 1].time > 180) out.add((r[i - 1].time + 60, null));
      if (i < 4) continue;
      var sum = 0, n = 0;
      for (var k = i - 4; k <= i; k++) {
        if (r[k].hrX10 > 0) (sum, n) = (sum + r[k].hrX10, n + 1);
      }
      out.add((r[i - 2].time, n == 5 && r[i].time - r[i - 4].time < 330 ? sum / 50 : null));
    }
    return HeartCurve(out);
  }

  (int, double)? _best(bool Function(double a, double b) better) {
    (int, double)? b;
    for (final (t, v) in points) {
      if (v != null && (b == null || better(v, b.$2))) b = (t, v);
    }
    return b;
  }

  (int, double)? get lowest => _best((a, b) => a < b);
  (int, double)? get highest => _best((a, b) => a > b);
}

/// A night with everything the Sleep and Body screens show.
class NightView {
  NightView(this.night, this.minutes, this.at);
  final Night night;
  final List<LogRecord> minutes;

  /// the time on the clock where the night was
  final DateTime Function(int unix) at;

  late final HeartCurve curve = HeartCurve.of(minutes);
  late final int? lowest = () {
    final v = [
      for (final m in minutes)
        if (m.hrX10 > 0) m.hrX10,
    ];
    return v.isEmpty ? null : (v.reduce(math.min) / 10).round();
  }();

  /// middle skin temperature, °C
  late final double? temperature = () {
    final v = [
      for (final m in minutes)
        if (m.tempC100 > 2000) m.tempC100,
    ]..sort();
    return v.isEmpty ? null : v[v.length ~/ 2] / 100;
  }();

  /// estimated stage of every minute in bed, or null with too little pulse
  late final List<Stage>? stage = stages(minutes, night);
  int stageMinutes(Stage s) => stage?.where((x) => x == s).length ?? 0;

  late final int moving = minutes.where((m) => m.flags & Flag.moving != 0).length;

  /// Minutes with movement in [n] equal parts of the night.
  List<int> movement(int n) {
    final out = List.filled(n, 0), length = night.end - night.start;
    for (final m in minutes) {
      if (m.flags & Flag.moving != 0) out[math.min(n - 1, (m.time - night.start) * n ~/ length)]++;
    }
    return out;
  }
}

/// A value of last night against the person's own nights before it.
class Compared {
  const Compared(this.value, this.usual, this.spread);
  final double value, usual, spread;

  /// -1 to 1 is the usual range
  double get place => (value - usual) / spread;
}

class DayView {
  DayView({required this.day, required this.minutes, required this.night, required this.before, required this.goals, required this.at});

  /// the time on the clock where the person was
  final DateTime Function(int unix) at;
  final DateTime day;
  final List<LogRecord> minutes;
  final NightView? night;

  /// up to 14 nights before this one, newest first
  final List<NightView> before;
  final Goals goals;

  late final HeartCurve curve = HeartCurve.of(minutes);
  late final List<int> zoneMinutes = zones([
    for (final m in minutes)
      if (m.flags & Flag.worn != 0) m.hrX10 / 10,
  ], goals.highest.toDouble());
  late final int? effortScore = minutes.isEmpty ? null : effort(zoneMinutes);

  /// Steps since midnight. Also from minutes without a clear pulse, which is often lost while walking. Null without any minutes.
  late final int? steps = minutes.isEmpty ? null : stepsByHour.reduce((a, b) => a + b);

  /// The same steps in the 24 hours of the clock on the wall.
  late final List<int> stepsByHour = () {
    final out = List.filled(24, 0);
    for (final m in minutes) {
      if (m.flags & Flag.charging == 0) out[at(m.time).hour] += m.steps;
    }
    return out;
  }();
  late final int? sleep = night == null ? null : sleepScore(asleep: night!.night.asleep, need: goals.need, inBed: night!.night.inBed);

  late final List<NightView> _good = [
    for (final n in before)
      if (n.night.hrv != null && n.night.rest != null) n,
  ];
  int get nightsKnown => _good.length;

  late final ReadyScore? readyScore = () {
    final n = night?.night;
    if (n == null || n.hrv == null || n.rest == null) return null;
    return ready(
      hrv: n.hrv!.toDouble(),
      hrvNights: [for (final b in _good) b.night.hrv!.toDouble()],
      rest: n.rest!,
      restNights: [for (final b in _good) b.night.rest!],
      asleep: n.asleep,
      need: goals.need,
    );
  }();

  /// The middle of the person's own nights, the same one the score uses.
  double get usualHrv => math.exp(_good.fold(0.0, (a, b) => a + math.log(b.night.hrv!)) / _good.length);
  double get usualRest => _good.fold(0.0, (a, b) => a + b.night.rest!) / _good.length;

  /// null until there are 7 nights to compare with
  Compared? compare(num? Function(NightView n) of, {required double floor}) {
    final v = night == null ? null : of(night!), old = [for (final b in before) ?of(b)?.toDouble()];
    if (v == null || old.length < 7) return null;
    final m = old.reduce((a, b) => a + b) / old.length;
    final s = math.sqrt(old.fold(0.0, (a, x) => a + (x - m) * (x - m)) / old.length);
    return Compared(v.toDouble(), m, math.max(floor, s));
  }

  /// The last minute of this day with a pulse in it.
  late final LogRecord? pulse = minutes.where((m) => m.flags & Flag.worn != 0 && m.hrX10 > 0).lastOrNull;

  bool get simulated => minutes.any((m) => m.flags & Flag.simulated != 0) || (night?.minutes.any((m) => m.flags & Flag.simulated != 0) ?? false);
}

/// Turns the minute log (oldest first) into days. A night belongs to the day it ends: from six in the evening to six in the evening.
/// Days follow the clock of the place where the minutes were made: [zone] gives minutes east of UTC.
class History {
  History(this.minutes, this.goals, {this.zone = phoneZone});
  final List<LogRecord> minutes;
  final Goals goals;
  final int Function(int unix) zone;
  final Map<DateTime, NightView?> _nights = {};
  final Map<DateTime, DayView> _days = {};

  DateTime at(int unix) => wallTime(unix, zone(unix));

  static int _key(DateTime day) => DateTime.utc(day.year, day.month, day.day).millisecondsSinceEpoch ~/ 86400000;
  Map<int, List<LogRecord>> _split(int later) {
    final out = <int, List<LogRecord>>{};
    var last = 0;
    for (final m in minutes) {
      if (m.time - last <= 30) continue; // the band's clock was put back a few minutes: the same minute twice counts once
      last = m.time;
      (out[(m.time + zone(m.time) * 60 + later) ~/ 86400] ??= []).add(m);
    }
    return out;
  }

  late final Map<int, List<LogRecord>> _byDay = _split(0), _byNight = _split(6 * 3600);

  NightView? nightOf(DateTime day) => _nights.putIfAbsent(day, () {
    final r = _byNight[_key(day)] ?? const [], n = night(r);
    return n == null
        ? null
        : NightView(n, [
            for (final m in r)
              if (m.time >= n.start && m.time < n.end) m,
          ], at);
  });

  DayView dayView(DateTime day) => _days.putIfAbsent(
    day,
    () => DayView(
      day: day,
      minutes: _byDay[_key(day)] ?? const [],
      night: nightOf(day),
      before: [for (var i = 1; i <= 14; i++) ?nightOf(addDays(day, -i))],
      goals: goals,
      at: at,
    ),
  );
}
