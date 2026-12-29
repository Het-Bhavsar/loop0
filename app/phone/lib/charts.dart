import 'dart:math' as math;

import 'package:material_ui/material_ui.dart';
import 'package:loop0/loop0.dart' show Stage;

import 'model/history.dart';
import 'theme.dart';

enum Hold { left, middle, right }

/// Draws [s] with its baseline at [y], like text in an SVG.
void _text(Canvas c, String s, double x, double y, {Hold hold = Hold.left, bool strong = false, double? within}) {
  final p = TextPainter(
    text: TextSpan(
      text: s,
      style: Type.body(13, 17, weight: strong ? 600 : 400, color: strong ? Tone.text : Tone.soft),
    ),
    textDirection: TextDirection.ltr,
  )..layout();
  var left = switch (hold) {
    Hold.left => x,
    Hold.middle => x - p.width / 2,
    Hold.right => x - p.width,
  };
  if (within != null) left = left.clamp(Gap.side, math.max(Gap.side, within - Gap.side - p.width));
  p.paint(c, Offset(left, y - p.computeDistanceToActualBaseline(TextBaseline.alphabetic)));
  p.dispose();
}

Paint _stroke(Color color, double width) => Paint()
  ..style = PaintingStyle.stroke
  ..color = color
  ..strokeWidth = width
  ..strokeCap = StrokeCap.round
  ..strokeJoin = StrokeJoin.round;

void _rule(Canvas c, double y, double x0, double x1) => c.drawLine(Offset(x0, y), Offset(x1, y), Paint()..color = Tone.line);

/// Lines, axis numbers and the curve: shared by Effort and Sleep.
void _curve(
  Canvas c,
  HeartCurve curve, {
  required int from,
  required int to,
  required double x0,
  required double x1,
  required double right,
  required List<double> lines,
  required int low,
  required int high,
  required (int, double)? mark,

  /// where on the axis a time lies, 0 to 1; null: evenly between [from] and [to]
  double Function(int t)? place,
}) {
  final top = lines.first, bottom = lines.last;
  double x(int t) => x0 + (place?.call(t) ?? (t - from) / (to - from)) * (x1 - x0);
  double y(double b) => bottom - (b - low) / (high - low) * (bottom - top);
  for (final (i, l) in lines.indexed) {
    _rule(c, l, x0, right);
    _text(c, '${(high - (high - low) * i / (lines.length - 1)).round()}', right, l - 4, hold: Hold.right);
  }
  final p = Path();
  var pen = false, before = 0.0;
  for (final (t, b) in curve.points) {
    if (b == null) {
      pen = false;
      continue;
    }
    final at = x(t);
    pen && at >= before ? p.lineTo(at, y(b)) : p.moveTo(at, y(b)); // clocks that go back an hour start a second line
    pen = true;
    before = at;
  }
  c.drawPath(p, _stroke(Tone.text, 2.25));
  if (mark case (final t, final b)) c.drawCircle(Offset(x(t), y(b)), 4.5, Paint()..color = Tone.green);
}

/// Heart rate from midnight to midnight. 168 high.
class DayPainter extends CustomPainter {
  DayPainter(this.day);
  final DayView day;

  @override
  void paint(Canvas c, Size s) {
    final right = s.width - Gap.side, best = day.curve.highest;
    final high = math.max(140, ((best?.$2 ?? 0) / 10).ceil() * 10), low = math.min(50, ((day.curve.lowest?.$2 ?? 60) / 10).floor() * 10);
    _rule(c, 137, Gap.side, right);
    // by the clock on the wall: a day on which the clocks change or a flight lands has not 24 hours, but the axis does
    double place(int t) => _minute(day.at(t)) / 1440;
    _curve(c, day.curve, from: 0, to: 1, x0: Gap.side, x1: right, right: right, lines: const [24, 69, 114], low: low, high: high, mark: best, place: place);
    if (best != null) {
      final x = Gap.side + place(best.$1) * (right - Gap.side), y = 114 - (best.$2 - low) / (high - low) * 90;
      final words = '${best.$2.round()} at ${_clock(day.at(best.$1))}';
      x > 130 ? _text(c, words, x - 14, y + 20, hold: Hold.right, strong: true) : _text(c, words, x + 14, y + 20, strong: true);
    }
    _text(c, '00:00', Gap.side, 158);
    _text(c, '12:00', s.width / 2, 158, hold: Hold.middle);
    _text(c, '24:00', right, 158, hold: Hold.right);
  }

  @override
  bool shouldRepaint(DayPainter o) => o.day != day;
}

/// Steps in each hour of the day, the busiest in green. 168 high.
class StepsPainter extends CustomPainter {
  StepsPainter(this.hours);
  final List<int> hours;

  @override
  void paint(Canvas c, Size s) {
    const top = 24.0, bottom = 137.0;
    final right = s.width - Gap.side, step = (right - Gap.side) / 24, best = hours.reduce(math.max);
    _rule(c, bottom, Gap.side, right);
    for (final (i, n) in hours.indexed) {
      if (n == 0) continue;
      final x = Gap.side + i * step, high = math.max(2.0, (bottom - top) * n / best);
      c.drawRRect(
        RRect.fromLTRBAndCorners(x + 1.5, bottom - high, x + step - 1.5, bottom, topLeft: const Radius.circular(2), topRight: const Radius.circular(2)),
        Paint()..color = n == best ? Tone.green : Tone.otherDays,
      );
    }
    _text(c, '00:00', Gap.side, 158);
    _text(c, '12:00', s.width / 2, 158, hold: Hold.middle);
    _text(c, '24:00', right, 158, hold: Hold.right);
  }

  @override
  bool shouldRepaint(StepsPainter o) => o.hours != hours;
}

double _minute(DateTime t) => t.hour * 60 + t.minute + t.second / 60;
String _clock(DateTime t) => '${t.hour.toString().padLeft(2, '0')}:${t.minute.toString().padLeft(2, '0')}';

/// Heart rate and movement through the night. 196 high.
class NightPainter extends CustomPainter {
  NightPainter(this.night);
  final NightView night;

  @override
  void paint(Canvas c, Size s) {
    final right = s.width - Gap.side, end = s.width - 58, n = night.night, best = night.curve.lowest;
    final high = (night.curve.highest?.$2 ?? 70).ceil(), low = (best?.$2 ?? 50).floor(), top = math.max(high, low + 10);
    _rule(c, 164, Gap.side, right);
    final moves = night.movement(28), step = (end - Gap.side - 3) / 27, most = math.max(8, moves.reduce(math.max));
    for (final (i, m) in moves.indexed) {
      if (m > 0) {
        c.drawRect(Rect.fromLTRB(Gap.side - .5 + i * step, 164 - math.max(3, 27 * m / most), Gap.side + 4.5 + i * step, 164), Paint()..color = Tone.moves);
      }
    }
    _curve(c, night.curve, from: n.start, to: n.end, x0: Gap.side, x1: end, right: right, lines: const [18, 54, 90], low: low, high: top, mark: best);
    if (best != null) {
      final x = Gap.side + (best.$1 - n.start) / (n.end - n.start) * (end - Gap.side);
      _text(c, '${best.$2.round()} at ${_clock(night.at(best.$1))}', x, 114, hold: Hold.middle, strong: true, within: s.width);
    }
    _text(c, _clock(night.at(n.start)), Gap.side, 186);
    _text(c, _clock(night.at(n.end)), end, 186, hold: Hold.right);
  }

  @override
  bool shouldRepaint(NightPainter o) => o.night != night;
}

/// Estimated sleep stages through the night, one row each: REM, light, deep. Awake is an empty stretch.
class StagePainter extends CustomPainter {
  StagePainter(this.stage);
  final List<Stage> stage;
  static const rows = [Stage.rem, Stage.light, Stage.deep];
  static const names = ['REM', 'Light', 'Deep'];

  @override
  void paint(Canvas c, Size s) {
    assert(rows.length == names.length, 'rows and names must stay in lockstep');
    const x0 = Gap.side + 52, h = 14.0, gap = 14.0;
    final end = s.width - Gap.side, step = (end - x0) / stage.length;
    for (final (r, k) in rows.indexed) {
      final y = r * (h + gap);
      _text(c, names[r], Gap.side, y + 12);
      c.drawRect(Rect.fromLTRB(x0, y, end, y + h), Paint()..color = Tone.quiet);
      for (var a = 0; a < stage.length;) {
        var b = a;
        while (b < stage.length && stage[b] == stage[a]) {
          b++;
        }
        if (stage[a] == k) c.drawRect(Rect.fromLTRB(x0 + a * step, y, x0 + b * step, y + h), Paint()..color = Tone.green);
        a = b;
      }
    }
  }

  @override
  bool shouldRepaint(StagePainter o) => o.stage != stage;
}

/// The pulse as the light sensor sees it, last five seconds, edge to edge.
class WavePainter extends CustomPainter {
  WavePainter(this.wave, this.full);
  final List<double> wave;

  /// samples across the full width
  final int full;

  @override
  void paint(Canvas c, Size s) {
    if (wave.length < 25) return;
    final low = wave.reduce(math.min), high = wave.reduce(math.max), span = math.max(high - low, 60);
    final p = Path(), step = s.width / (full - 1), start = full - wave.length;
    for (final (i, v) in wave.indexed) {
      final x = (start + i) * step, y = s.height * (0.875 - 0.6875 * (v - low) / span);
      i == 0 ? p.moveTo(x, y) : p.lineTo(x, y);
    }
    c.drawPath(p, _stroke(Tone.green, 2.5)..strokeCap = StrokeCap.butt);
  }

  @override
  bool shouldRepaint(WavePainter o) => true;
}

/// Where last night lies in the person's own range: the green stretch is the middle one.
class RangePainter extends CustomPainter {
  RangePainter(this.place);

  /// -1 to 1 is usual; null draws the empty track
  final double? place;
  @override
  void paint(Canvas c, Size s) {
    c.scale(s.width / 110);
    final y = s.height * 110 / s.width / 2;
    c.drawLine(Offset(2, y), Offset(108, y), _stroke(Tone.quiet, 8)..strokeCap = StrokeCap.butt);
    if (place == null) return;
    c.drawLine(Offset(30, y), Offset(80, y), _stroke(Tone.usual, 8)..strokeCap = StrokeCap.butt);
    final x = (55 + 25 * place!).clamp(4.0, 106.0);
    c.drawLine(Offset(x, y - 8), Offset(x, y + 8), _stroke(Tone.text, 3.5));
  }

  @override
  bool shouldRepaint(RangePainter o) => o.place != place;
}

/// ECG on squared paper. A strong square is one second wide and one millivolt high. Shows the newest seconds that fit.
class EcgPainter extends CustomPainter {
  EcgPainter(this.uv, {this.from});

  /// null: did not arrive. The trace stays open there.
  final List<int?> uv;

  /// first sample to show; null follows the end
  final int? from;
  static const double second = 97.5;

  @override
  void paint(Canvas c, Size s) {
    final base = s.height * 176 / 230;
    c.clipRect(Offset.zero & s);
    c.drawColor(Tone.white, BlendMode.src);
    for (final (step, color) in [(second / 5, Tone.gridLight), (second, Tone.gridStrong)]) {
      final p = Paint()..color = color;
      for (var x = 0.0; x <= s.width + .1; x += step) {
        c.drawLine(Offset(x, 0), Offset(x, s.height), p);
      }
      for (var y = base % step; y <= s.height; y += step) {
        c.drawLine(Offset(0, y), Offset(s.width, y), p);
      }
    }
    final line = _stroke(Tone.text, 2);
    if (uv.length < 2) {
      c.drawLine(Offset(0, base), Offset(s.width, base), line);
      return;
    }
    final fit = (s.width / second * 250).ceil(), a = from ?? math.max(0, uv.length - fit), b = math.min(uv.length, a + fit + 1);
    if (b - a < 2) return;
    // the skin adds a slow drift; the middle of what is on screen goes on the base line
    final sorted = uv.sublist(a, b).nonNulls.toList()..sort();
    if (sorted.isEmpty) return;
    final zero = sorted[sorted.length ~/ 2], p = Path();
    var pen = false;
    for (var i = a; i < b; i++) {
      final v = uv[i];
      if (v != null) {
        final x = (i - a) / 250 * second, y = base - (v - zero) / 1000 * second;
        pen ? p.lineTo(x, y) : p.moveTo(x, y);
      }
      pen = v != null;
    }
    c.drawPath(p, line);
  }

  @override
  bool shouldRepaint(EcgPainter o) => true;
}
