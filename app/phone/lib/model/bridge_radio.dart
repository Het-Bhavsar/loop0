import 'dart:io';
import 'dart:typed_data';

import 'package:loop0/loop0.dart' show UpdateLink;

import 'radio.dart';

/// For development only: talks to the firmware simulator on a computer (tool/bridge.py) instead of a real band.
/// Compiled in with --dart-define=LOOP0_BRIDGE=127.0.0.1:8050.
class BridgeRadio implements BandRadio {
  const BridgeRadio(this.address);
  final String address;
  @override
  Future<RadioState> prepare() async => RadioState.ready;
  @override
  Stream<FoundBand> search() async* {
    await Future<void>.delayed(const Duration(milliseconds: 800));
    yield const FoundBand('bridge', -50);
  }

  @override
  BandLink band(String id) => _BridgeLink(address.split(':').first, int.parse(address.split(':').last));
}

class _BridgeLink implements BandLink {
  _BridgeLink(this.host, this.port);
  final String host;
  final int port;
  Socket? _socket;
  @override
  UpdateLink? get update => null;
  @override
  Future<void> link() async => _socket ??= await Socket.connect(host, port, timeout: const Duration(seconds: 5));

  @override
  Future<void> open(void Function(Uint8List) onFrame, void Function() onClose) async {
    await link();
    var b = Uint8List(0);
    _socket!.listen(
      (d) {
        b = Uint8List.fromList([...b, ...d]);
        while (b.length >= 2 && b.length >= 2 + (b[0] | b[1] << 8)) {
          final n = b[0] | b[1] << 8;
          onFrame(Uint8List.sublistView(b, 2, 2 + n));
          b = Uint8List.sublistView(b, 2 + n);
        }
      },
      onDone: onClose,
      onError: (Object _) => onClose(),
      cancelOnError: true,
    );
  }

  @override
  Future<void> send(Uint8List f) async => _socket!.add([f.length & 255, f.length >> 8, ...f]);
  @override
  Future<void> close() async => _socket?.destroy();
}
