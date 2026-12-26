import 'dart:async';

import 'package:loop0/loop0.dart';

enum RadioState { ready, off, denied, missing }

class FoundBand {
  const FoundBand(this.id, this.strength);
  final String id;

  /// dBm, nearer to 0 is closer
  final int strength;
}

/// A link to one band. [link] only connects: the band then runs one light down its bar until the phone pairs.
/// [open] pairs, if needed, and starts the flow of frames.
abstract interface class BandLink implements Transport {
  Future<void> link();

  /// The way to its update service, or null when there is no radio in between.
  UpdateLink? get update;
}

abstract interface class BandRadio {
  /// Asks for permission the first time.
  Future<RadioState> prepare();
  Stream<FoundBand> search();
  BandLink band(String id);
}
