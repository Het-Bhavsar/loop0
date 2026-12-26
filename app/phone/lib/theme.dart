import 'package:flutter/material.dart';

/// Every colour, size and text style of the app. From app/README.md and the eight screen designs.
abstract final class Tone {
  static const ground = Color(0xFFF6F8F8);
  static const picture = Color(0xFFDDE3E4);
  static const white = Color(0xFFFFFFFF);
  static const text = Color(0xFF12181A);
  static const soft = Color(0xFF566166);

  /// second text on the picture, a little darker to stay readable
  static const softOnPicture = Color(0xFF465156);
  static const line = Color(0xFFD9DFE0);
  static const empty = Color(0xFFD3DBDC);

  /// the one colour, for data only
  static const green = Color(0xFF0B7A55);
  static const quiet = Color(0xFFE3E9E9);
  static const zoneTrack = Color(0xFFE8EDED);
  static const zones = [Color(0xFF8CC7AF), Color(0xFF4FA585), green, Color(0xFF075A3F), Color(0xFF043A29)];
  static const otherDays = Color(0xFFBFCACC);
  static const moves = Color(0xFF8A979B);
  static const usual = Color(0xFFA9C9BD);
  static const gridLight = Color(0xFFE9F1EE);
  static const gridStrong = Color(0xFFCFE0DA);
  static const lightOn = Color(0xFFFFFFFF);
  static const lightOff = Color(0xFF050202);
}

abstract final class Gap {
  static const double side = 24, top = 26;
  static const double button = 54, touch = 44, row = 56, nav = 64, navPad = 16;
  static const double radius = 14;

  /// on a tablet the screen stays as wide as a large phone
  static const double widest = 480;
}

abstract final class Type {
  static const _display = 'Red Hat Display', _text = 'Red Hat Text';

  /// [line] is the line height in pixels, as in the designs.
  static TextStyle _of(String family, double size, double line, int weight, double spacing, Color color, bool numbers) => TextStyle(
    fontFamily: family,
    fontSize: size,
    height: line / size,
    leadingDistribution: TextLeadingDistribution.even,
    fontWeight: FontWeight.values[weight ~/ 100 - 1],
    fontVariations: [FontVariation.weight(weight.toDouble())],
    letterSpacing: spacing,
    color: color,
    decoration: TextDecoration.none,
    fontFeatures: numbers ? const [FontFeature.tabularFigures()] : null,
  );

  static TextStyle display(double size, double line, {int weight = 600, double spacing = 0, Color color = Tone.text}) =>
      _of(_display, size, line, weight, spacing, color, false);
  static TextStyle number(double size, double line, {int weight = 500, double spacing = 0, Color color = Tone.text}) =>
      _of(_display, size, line, weight, spacing, color, true);
  static TextStyle body(double size, double line, {int weight = 400, Color color = Tone.text, bool numbers = false}) =>
      _of(_text, size, line, weight, 0, color, numbers);

  static final title = display(24, 30, spacing: -0.2);
  static final heading = display(18, 24);
  static final sub = body(15, 21, color: Tone.soft);
  static final note = body(14, 20, color: Tone.soft);
  static final small = body(14, 19, color: Tone.soft);
  static final button = body(17, 22, weight: 600);
  static final huge = number(120, 98, spacing: -4.2);
}

ThemeData appTheme() => ThemeData(
  useMaterial3: true,
  fontFamily: Type._text,
  scaffoldBackgroundColor: Tone.ground,
  colorScheme: const ColorScheme.light(
    primary: Tone.text,
    onPrimary: Tone.white,
    secondary: Tone.green,
    surface: Tone.ground,
    onSurface: Tone.text,
    outline: Tone.line,
  ),
  splashFactory: NoSplash.splashFactory,
  highlightColor: Colors.transparent,
  dividerColor: Tone.line,
);
