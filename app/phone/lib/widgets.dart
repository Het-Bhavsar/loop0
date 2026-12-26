import 'dart:math' as math;

import 'package:flutter/cupertino.dart' show CupertinoPicker, FixedExtentScrollController;
import 'package:flutter/material.dart';

import 'theme.dart';

/// A page that lets [Spacer]s push its last lines to the bottom, and scrolls when the phone is small or the text large.
class PageBody extends StatelessWidget {
  const PageBody({super.key, required this.children, this.bottom = true});
  final List<Widget> children;

  /// keep clear of the bottom edge of the phone
  final bool bottom;

  @override
  Widget build(BuildContext context) => LayoutBuilder(
    builder: (context, box) => SingleChildScrollView(
      child: ConstrainedBox(
        constraints: BoxConstraints(minHeight: box.maxHeight),
        child: IntrinsicHeight(
          child: Padding(
            padding: EdgeInsets.only(bottom: bottom ? MediaQuery.paddingOf(context).bottom : 0),
            child: Column(crossAxisAlignment: CrossAxisAlignment.stretch, children: children),
          ),
        ),
      ),
    ),
  );
}

/// Left and right margin of the text on every screen.
class Side extends StatelessWidget {
  const Side({super.key, required this.child, this.top = 0, this.bottom = 0});
  final Widget child;
  final double top, bottom;
  @override
  Widget build(BuildContext context) => Padding(padding: EdgeInsets.fromLTRB(Gap.side, top, Gap.side, bottom), child: child);
}

class Header extends StatelessWidget {
  const Header({super.key, required this.title, required this.sub, this.trailing, this.onPicture = false, this.close = false});
  final String title, sub;
  final Widget? trailing;
  final bool onPicture, close;

  /// How much higher the two lines are than in the designs, because of large text or a line that wraps. The picture under them moves down by this much.
  static double extra(BuildContext context, {required String title, required String sub, double beside = 60}) {
    final width = MediaQuery.sizeOf(context).width - 2 * Gap.side - beside;
    var h = 0.0;
    for (final (text, style) in [(title, Type.title), (sub, Type.sub)]) {
      final p = TextPainter(
        text: TextSpan(text: text, style: style),
        textDirection: TextDirection.ltr,
        textScaler: MediaQuery.textScalerOf(context),
      )..layout(maxWidth: width);
      h += p.height;
      p.dispose();
    }
    return math.max(0, h - 51);
  }

  @override
  Widget build(BuildContext context) => Padding(
    padding: EdgeInsets.fromLTRB(Gap.side, Gap.top + MediaQuery.paddingOf(context).top, Gap.side, 0),
    child: Row(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Expanded(
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Semantics(header: true, child: Text(title, style: Type.title)),
              Text(sub, style: onPicture ? Type.sub.copyWith(color: Tone.softOnPicture) : Type.sub),
            ],
          ),
        ),
        if (close)
          Transform.translate(
            offset: const Offset(10, -8),
            child: Tap(
              label: 'Close',
              onTap: () => Navigator.of(context).maybePop(),
              child: const SizedBox.square(
                dimension: Gap.touch,
                child: Center(child: LineIcon(IconPaths.close, weight: 2)),
              ),
            ),
          ),
        ?trailing,
      ],
    ),
  );
}

/// A touch area that says what it is to a screen reader and dims while pressed.
class Tap extends StatefulWidget {
  const Tap({super.key, required this.child, required this.onTap, this.label, this.selected});
  final Widget child;
  final VoidCallback? onTap;
  final String? label;
  final bool? selected;
  @override
  State<Tap> createState() => _TapState();
}

class _TapState extends State<Tap> {
  bool _down = false;
  @override
  Widget build(BuildContext context) => Semantics(
    button: true,
    enabled: widget.onTap != null,
    selected: widget.selected,
    label: widget.label,
    excludeSemantics: widget.label != null,
    onTap: widget.label != null ? widget.onTap : null,
    child: GestureDetector(
      behavior: HitTestBehavior.opaque,
      onTap: widget.onTap,
      onTapDown: widget.onTap == null ? null : (_) => setState(() => _down = true),
      onTapUp: (_) => setState(() => _down = false),
      onTapCancel: () => setState(() => _down = false),
      child: Opacity(opacity: _down ? 0.6 : 1, child: widget.child),
    ),
  );
}

enum ButtonKind { main, second }

class BigButton extends StatelessWidget {
  const BigButton(this.text, {super.key, required this.onTap, this.kind = ButtonKind.main});
  final String text;
  final VoidCallback? onTap;
  final ButtonKind kind;
  @override
  Widget build(BuildContext context) {
    final (back, front) = onTap == null
        ? (Tone.empty, Tone.soft)
        : switch (kind) {
            ButtonKind.main => (Tone.text, Tone.white),
            ButtonKind.second => (Tone.quiet, Tone.text),
          };
    return Tap(
      onTap: onTap,
      child: Container(
        constraints: const BoxConstraints(minHeight: Gap.button),
        padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 6),
        alignment: Alignment.center,
        decoration: BoxDecoration(color: back, borderRadius: BorderRadius.circular(Gap.radius)),
        child: Text(
          text,
          textAlign: TextAlign.center,
          style: Type.button.copyWith(color: front),
        ),
      ),
    );
  }
}

/// Two buttons side by side, equally high also when one text wraps.
class ButtonPair extends StatelessWidget {
  const ButtonPair(this.left, this.right, {super.key});
  final Widget left, right;
  @override
  Widget build(BuildContext context) => IntrinsicHeight(
    child: Row(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        Expanded(child: left),
        const SizedBox(width: 10),
        Expanded(child: right),
      ],
    ),
  );
}

/// The band's four lights as a bar: every score and the battery.
class FourBar extends StatelessWidget {
  const FourBar(this.value, {super.key, this.small = false});
  final num value;
  final bool small;
  @override
  Widget build(BuildContext context) => ExcludeSemantics(
    child: SizedBox(
      height: small ? 8 : 12,
      child: CustomPaint(painter: _FourBarPainter(value.toDouble(), small ? 3 : 5), size: Size.infinite),
    ),
  );
}

class _FourBarPainter extends CustomPainter {
  _FourBarPainter(this.value, this.gap);
  final double value, gap;
  @override
  void paint(Canvas c, Size s) {
    final w = (s.width - 3 * gap) / 4;
    for (var i = 0; i < 4; i++) {
      final r = Rect.fromLTWH(i * (w + gap), 0, w, s.height), shape = RRect.fromRectAndRadius(r, Radius.circular(s.height / 2));
      c.drawRRect(shape, Paint()..color = Tone.empty);
      final part = ((value - 25 * i) / 25).clamp(0.0, 1.0);
      if (part == 0) continue;
      c.save();
      c.clipRRect(shape);
      c.drawRect(Rect.fromLTWH(r.left, 0, w * part, s.height), Paint()..color = Tone.green);
      c.restore();
    }
  }

  @override
  bool shouldRepaint(_FourBarPainter o) => o.value != value || o.gap != gap;
}

/// Keeps a large number on one line, however wide the phone is and however large the text.
class OneLine extends StatelessWidget {
  const OneLine(this.text, this.style, {super.key});
  final String text;
  final TextStyle style;
  @override
  Widget build(BuildContext context) => FittedBox(
    fit: BoxFit.scaleDown,
    alignment: Alignment.centerLeft,
    child: Text(text, style: style, maxLines: 1, textScaler: TextScaler.noScaling),
  );
}

/// How much wider this phone is than the designs, which are 390 wide.
double _scale(BuildContext context) => math.min(MediaQuery.sizeOf(context).width, Gap.widest) / 390;

/// The product picture with the four lights drawn over it. The sizes are those of the designs; a wider phone gets a larger picture.
class BandPicture extends StatelessWidget {
  const BandPicture({super.key, required this.left, required this.top, required this.width, this.drop = 0, this.lights, required this.label});
  final double left, top, width, drop;

  /// which lights are on, bottom one first; null shows the picture as it is
  final List<bool>? lights;
  final String label;

  @override
  Widget build(BuildContext context) {
    final k = _scale(context);
    return Semantics(
      image: true,
      label: label,
      child: ClipRect(
        child: ColoredBox(
          color: Tone.picture,
          child: Stack(
            children: [
              Positioned(
                left: left * k,
                top: top * k + drop + MediaQuery.paddingOf(context).top,
                width: width * k,
                height: width * k * 726 / 974,
                child: CustomPaint(foregroundPainter: lights == null ? null : _LightsPainter(lights!), child: const _BandImage()),
              ),
            ],
          ),
        ),
      ),
    );
  }

  /// The picture gives way when the phone is too short for what stands below it ([rest] high), so nothing needs scrolling.
  static double height(BuildContext context, double wanted, double rest, [double drop = 0]) {
    final m = MediaQuery.of(context);
    return math.max(180 + drop, math.min(wanted * _scale(context) + drop + m.padding.top, m.size.height - rest - m.padding.bottom));
  }
}

class _BandImage extends StatelessWidget {
  const _BandImage();
  @override
  Widget build(BuildContext context) => Image.asset('assets/band.webp', fit: BoxFit.fill, filterQuality: FilterQuality.medium, excludeFromSemantics: true);
}

/// The band with the place for the finger: the steel pad in its long side. Stands on the bottom edge, so a taller phone shows more of it.
class FingerPicture extends StatelessWidget {
  const FingerPicture({super.key, required this.finger});
  final bool finger;
  @override
  Widget build(BuildContext context) {
    final k = _scale(context);
    return Semantics(
      image: true,
      label: finger ? 'A finger resting on the steel pad in the long side of the band' : 'The band with nothing touching the steel pad in its long side',
      child: ClipRect(
        child: ColoredBox(
          color: Tone.picture,
          child: Stack(
            children: [
              Positioned.fill(
                child: FittedBox(
                  fit: BoxFit.scaleDown,
                  alignment: Alignment.bottomCenter,
                  child: SizedBox(
                    width: 390 * k,
                    height: 288 * k,
                    child: Stack(
                      clipBehavior: Clip.none,
                      children: [
                        Positioned(
                          left: 16 * k,
                          bottom: -21 * k,
                          width: 420 * k,
                          height: 313 * k,
                          child: CustomPaint(foregroundPainter: finger ? const _FingerPainter() : null, child: const _BandImage()),
                        ),
                        if (finger)
                          Positioned(
                            left: 58 * k,
                            bottom: 82 * k,
                            width: 84,
                            child: ExcludeSemantics(
                              child: Text('One finger here', style: Type.body(15, 19, weight: 600, color: Tone.white), textScaler: TextScaler.noScaling),
                            ),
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
    );
  }
}

class _LightsPainter extends CustomPainter {
  _LightsPainter(this.on);
  final List<bool> on;
  static const _slits = [
    [610.0, 312.0, 620.0, 330.0, 624.0, 354.0],
    [645.0, 300.0, 654.0, 318.0, 658.0, 342.0],
    [679.0, 287.0, 689.0, 305.0, 693.0, 329.0],
    [713.0, 275.0, 722.0, 293.0, 726.0, 317.0],
  ];
  @override
  void paint(Canvas c, Size s) {
    c.scale(s.width / 974);
    for (final (i, q) in _slits.indexed) {
      c.drawPath(
        Path()
          ..moveTo(q[0], q[1])
          ..quadraticBezierTo(q[2], q[3], q[4], q[5]),
        Paint()
          ..style = PaintingStyle.stroke
          ..strokeWidth = 11
          ..strokeCap = StrokeCap.round
          ..color = on[i] ? Tone.lightOn : Tone.lightOff,
      );
    }
  }

  @override
  bool shouldRepaint(_LightsPainter o) => true;
}

class _FingerPainter extends CustomPainter {
  const _FingerPainter();
  @override
  void paint(Canvas c, Size s) {
    c.scale(s.width / 974);
    const centre = Offset(255, 272);
    c.drawCircle(centre, 62, Paint()..color = Tone.white.withValues(alpha: 0.55));
    final p = Paint()
      ..style = PaintingStyle.stroke
      ..color = Tone.green;
    c.drawCircle(centre, 62, p..strokeWidth = 10);
    c.drawLine(const Offset(244, 334), const Offset(228, 388), p..strokeWidth = 8);
  }

  @override
  bool shouldRepaint(_FingerPainter o) => false;
}

/// LOOPØ as it is drawn on the boards: thin strokes, and a zero with the slash inside.
class NameMark extends StatelessWidget {
  const NameMark({super.key, required this.height});

  /// height of the letters
  final double height;
  @override
  Widget build(BuildContext context) => Semantics(
    label: 'LOOP\u00D8',
    image: true,
    child: CustomPaint(size: Size(3.66 * height / .68, .8 * height / .68), painter: _NamePainter()),
  );
}

class _NamePainter extends CustomPainter {
  @override
  void paint(Canvas c, Size s) {
    c.scale(s.width / 3.66);
    c.translate(.06, .06);
    final p = Path()
      ..moveTo(0, 0)
      ..lineTo(0, .68)
      ..lineTo(.42, .68);
    for (final x in [.76, 1.52, 3.04]) {
      p.addOval(Rect.fromLTWH(x, 0, .5, .68));
    }
    p
      ..moveTo(2.28, .68)
      ..lineTo(2.28, 0)
      ..lineTo(2.52, 0)
      ..arcToPoint(const Offset(2.52, .4), radius: const Radius.circular(.2))
      ..lineTo(2.28, .4);
    double x(double a) => 3.29 + .25 * math.cos(a);
    double y(double a) => .34 + .34 * math.sin(a);
    const a = 150 * math.pi / 180, b = -30 * math.pi / 180;
    p
      ..moveTo(x(a), y(a))
      ..lineTo(x(b), y(b));
    c.drawPath(
      p,
      Paint()
        ..style = PaintingStyle.stroke
        ..strokeWidth = .12
        ..strokeCap = StrokeCap.round
        ..strokeJoin = StrokeJoin.round
        ..color = Tone.text,
    );
  }

  @override
  bool shouldRepaint(_NamePainter o) => false;
}

/// The few icons of the app, drawn with lines on a 24 x 24 field.
abstract final class IconPaths {
  static Path close() => Path()
    ..moveTo(6, 6)
    ..lineTo(18, 18)
    ..moveTo(18, 6)
    ..lineTo(6, 18);
  static Path next() => Path()
    ..moveTo(9, 5)
    ..lineTo(16, 12)
    ..lineTo(9, 19);
  static Path today() => Path()
    ..moveTo(4, 11.2)
    ..lineTo(12, 4.5)
    ..lineTo(20, 11.2)
    ..lineTo(20, 19)
    ..arcToPoint(const Offset(19, 20), radius: const Radius.circular(1))
    ..lineTo(14.8, 20)
    ..lineTo(14.8, 14.8)
    ..lineTo(9.2, 14.8)
    ..lineTo(9.2, 20)
    ..lineTo(5, 20)
    ..arcToPoint(const Offset(4, 19), radius: const Radius.circular(1))
    ..close();
  static Path body() => Path()
    ..moveTo(12, 19.6)
    ..cubicTo(12, 19.6, 4.2, 15, 4.2, 9.4)
    ..arcToPoint(const Offset(12, 7.6), radius: const Radius.circular(4.1))
    ..arcToPoint(const Offset(19.8, 9.4), radius: const Radius.circular(4.1))
    ..cubicTo(19.8, 15, 12, 19.6, 12, 19.6)
    ..close();
  static Path ecg() => Path()
    ..moveTo(3, 13)
    ..lineTo(7, 13)
    ..lineTo(9, 6)
    ..lineTo(13, 19)
    ..lineTo(15.4, 11)
    ..lineTo(16.6, 13)
    ..lineTo(21, 13);
  static Path band() => Path()
    ..moveTo(8, 7.5)
    ..lineTo(8, 4)
    ..lineTo(16, 4)
    ..lineTo(16, 7.5)
    ..moveTo(8, 16.5)
    ..lineTo(8, 20)
    ..lineTo(16, 20)
    ..lineTo(16, 16.5)
    ..addRRect(RRect.fromRectAndRadius(const Rect.fromLTWH(6.5, 7.5, 11, 9), const Radius.circular(2.6)));
  static Path check() => Path()
    ..moveTo(5.5, 12.5)
    ..lineTo(10, 17)
    ..lineTo(18.5, 7.5);
}

class LineIcon extends StatelessWidget {
  const LineIcon(this.path, {super.key, this.size = 24, this.weight = 2, this.color = Tone.text});
  final Path Function() path;
  final double size, weight;
  final Color color;
  @override
  Widget build(BuildContext context) => CustomPaint(size: Size.square(size), painter: _IconPainter(path(), weight, color));
}

class _IconPainter extends CustomPainter {
  _IconPainter(this.path, this.weight, this.color);
  final Path path;
  final double weight;
  final Color color;
  @override
  void paint(Canvas c, Size s) {
    c.scale(s.width / 24);
    c.drawPath(
      path,
      Paint()
        ..style = PaintingStyle.stroke
        ..strokeWidth = weight
        ..strokeCap = StrokeCap.round
        ..strokeJoin = StrokeJoin.round
        ..color = color,
    );
  }

  @override
  bool shouldRepaint(_IconPainter o) => o.color != color || o.weight != weight;
}

/// A line of a list: words left, something right, a hairline above, below or both.
class ListRow extends StatelessWidget {
  const ListRow({
    super.key,
    required this.text,
    this.trailing,
    this.onTap,
    this.above = false,
    this.below = true,
    this.height = Gap.button,
    this.strong = false,
    this.label,
  });
  final String text;
  final Widget? trailing;
  final VoidCallback? onTap;
  final bool above, below, strong;
  final double height;
  final String? label;

  static const Widget arrow = LineIcon(IconPaths.next, size: 20, color: Tone.soft);

  @override
  Widget build(BuildContext context) {
    final row = Container(
      constraints: BoxConstraints(minHeight: height),
      decoration: BoxDecoration(
        border: Border(
          top: above ? const BorderSide(color: Tone.line) : BorderSide.none,
          bottom: below ? const BorderSide(color: Tone.line) : BorderSide.none,
        ),
      ),
      child: Row(
        children: [
          Expanded(
            child: Text(text, style: Type.body(16, 21, weight: strong ? 500 : 400)),
          ),
          ?trailing,
        ],
      ),
    );
    return onTap == null ? row : Tap(onTap: onTap, label: label, child: row);
  }
}

class CheckBoxMark extends StatelessWidget {
  const CheckBoxMark({super.key, required this.on, required this.onTap, required this.label});
  final bool on;
  final VoidCallback onTap;
  final String label;
  @override
  Widget build(BuildContext context) => Semantics(
    checked: on,
    enabled: true,
    label: label,
    onTap: onTap,
    excludeSemantics: true,
    child: GestureDetector(
      behavior: HitTestBehavior.opaque,
      onTap: onTap,
      child: SizedBox(
        width: Gap.touch,
        height: Gap.button,
        child: Align(
          alignment: Alignment.centerRight,
          child: Padding(
            padding: const EdgeInsets.only(right: 3),
            child: Container(
              width: 24,
              height: 24,
              decoration: BoxDecoration(
                color: on ? Tone.green : Tone.white,
                borderRadius: BorderRadius.circular(3),
                border: on ? null : Border.all(color: Tone.soft, width: 1.5),
              ),
              child: on ? const LineIcon(IconPaths.check, weight: 3.2, color: Tone.white) : null,
            ),
          ),
        ),
      ),
    ),
  );
}

/// Asks before something that cannot be undone.
Future<bool> confirm(BuildContext context, {required String title, required String text, required String yes}) async =>
    await sheet<bool>(
      context,
      (c) => Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        mainAxisSize: MainAxisSize.min,
        children: [
          Text(title, style: Type.title),
          const SizedBox(height: 8),
          Text(text, style: Type.body(16, 23, color: Tone.soft)),
          const SizedBox(height: 24),
          BigButton(yes, onTap: () => Navigator.of(c).pop(true)),
          const SizedBox(height: 10),
          BigButton('Keep it', kind: ButtonKind.second, onTap: () => Navigator.of(c).pop(false)),
        ],
      ),
    ) ??
    false;

Future<T?> sheet<T>(BuildContext context, WidgetBuilder builder) => showModalBottomSheet<T>(
  context: context,
  backgroundColor: Tone.ground,
  isScrollControlled: true,
  constraints: const BoxConstraints(maxWidth: Gap.widest),
  shape: const RoundedRectangleBorder(borderRadius: BorderRadius.vertical(top: Radius.circular(20))),
  builder: (c) => SafeArea(
    child: SingleChildScrollView(
      child: Padding(padding: const EdgeInsets.fromLTRB(Gap.side, 28, Gap.side, 20), child: builder(c)),
    ),
  ),
);

/// One wheel of a picker. A screen reader can move it up and down.
class _Wheel extends StatelessWidget {
  const _Wheel({required this.words, required this.start, required this.onChange, this.loop = false});
  final List<String> words;
  final int start;
  final ValueChanged<int> onChange;
  final bool loop;
  @override
  Widget build(BuildContext context) => CupertinoPicker(
    scrollController: FixedExtentScrollController(initialItem: start),
    itemExtent: 44,
    looping: loop,
    selectionOverlay: null,
    onSelectedItemChanged: onChange,
    children: [
      for (final w in words)
        Center(
          child: Text(w, style: Type.number(22, 28, weight: 600), textScaler: TextScaler.noScaling),
        ),
    ],
  );
}

Future<int?> _pick(BuildContext context, {required String title, String? text, required Widget wheels, required int Function() value}) => sheet<int>(
  context,
  (c) => Column(
    crossAxisAlignment: CrossAxisAlignment.stretch,
    mainAxisSize: MainAxisSize.min,
    children: [
      Text(title, style: Type.title),
      if (text != null) ...[const SizedBox(height: 8), Text(text, style: Type.body(16, 23, color: Tone.soft))],
      const SizedBox(height: 12),
      SizedBox(
        height: 180,
        child: Stack(
          alignment: Alignment.center,
          children: [
            Container(
              height: 44,
              decoration: BoxDecoration(color: Tone.quiet, borderRadius: BorderRadius.circular(Gap.radius)),
            ),
            wheels,
          ],
        ),
      ),
      const SizedBox(height: 16),
      BigButton('Done', onTap: () => Navigator.of(c).pop(value())),
    ],
  ),
);

/// One of [values], or null when the person closes the sheet.
Future<int?> pickNumber(
  BuildContext context, {
  required String title,
  String? text,
  required List<int> values,
  required int value,
  required String Function(int) words,
}) {
  final found = values.indexWhere((v) => v >= value);
  var i = found < 0 ? values.length - 1 : found;
  return _pick(
    context,
    title: title,
    text: text,
    value: () => values[i],
    wheels: _Wheel(words: [for (final v in values) words(v)], start: i, onChange: (n) => i = n),
  );
}

/// A time of day, in minutes after midnight.
Future<int?> pickTime(BuildContext context, {required String title, String? text, required int value}) {
  var h = value ~/ 60, m = value % 60;
  List<String> count(int n) => [for (var i = 0; i < n; i++) i.toString().padLeft(2, '0')];
  return _pick(
    context,
    title: title,
    text: text,
    value: () => h * 60 + m,
    wheels: Row(
      mainAxisAlignment: MainAxisAlignment.center,
      children: [
        SizedBox(
          width: 90,
          child: _Wheel(words: count(24), start: h, loop: true, onChange: (n) => h = n),
        ),
        Text(':', style: Type.number(22, 28, weight: 600)),
        SizedBox(
          width: 90,
          child: _Wheel(words: count(60), start: m, loop: true, onChange: (n) => m = n),
        ),
      ],
    ),
  );
}

/// Something the person should know or do, in plain words.
class Notice extends StatelessWidget {
  const Notice(this.text, {super.key});
  final String text;
  @override
  Widget build(BuildContext context) => Semantics(
    liveRegion: true,
    child: Container(
      padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 13),
      decoration: BoxDecoration(color: Tone.quiet, borderRadius: BorderRadius.circular(Gap.radius)),
      child: Text(text, style: Type.body(15, 21, weight: 500)),
    ),
  );
}

/// Words that can be tapped, 44 high.
class TextLink extends StatelessWidget {
  const TextLink(this.text, {super.key, required this.onTap});
  final String text;
  final VoidCallback onTap;
  @override
  Widget build(BuildContext context) => Tap(
    onTap: onTap,
    child: ConstrainedBox(
      constraints: const BoxConstraints(minHeight: Gap.touch, minWidth: Gap.touch),
      child: Center(
        widthFactor: 1,
        heightFactor: 1,
        child: Text(text, textAlign: TextAlign.center, style: Type.body(15, 21, weight: 600)),
      ),
    ),
  );
}
