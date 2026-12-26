import 'dart:io';
import 'dart:typed_data';

import 'package:loop0/loop0.dart';

/// The real firmware core on this computer, with made-up signals: firmware/tests, make sim.
class SimulatedBand implements Transport {
  SimulatedBand(this.arguments, [this.environment = const {}]);
  final List<String> arguments;
  final Map<String, String> environment;
  late Process _process;

  @override
  Future<void> open(void Function(Uint8List) onFrame, void Function() onClose) async {
    _process = await Process.start('../../firmware/tests/band_sim', arguments, environment: environment);
    var b = Uint8List(0);
    _process.stdout.listen((d) {
      b = Uint8List.fromList([...b, ...d]);
      while (b.length >= 2 && b.length >= 2 + (b[0] | b[1] << 8)) {
        final n = b[0] | b[1] << 8;
        onFrame(Uint8List.fromList(b.sublist(2, 2 + n)));
        b = b.sublist(2 + n);
      }
    });
    _process.exitCode.then((_) => onClose());
  }

  @override
  Future<void> send(Uint8List f) async => _process.stdin.add([f.length & 255, f.length >> 8, ...f]);
  @override
  Future<void> close() async => _process.kill(ProcessSignal.sigkill);
}
