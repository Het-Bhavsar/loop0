import 'dart:typed_data';

import 'protocol.dart';

/// CRC-16/CCITT-FALSE
int crc16(List<int> bytes) {
  var c = 0xFFFF;
  for (final b in bytes) {
    c ^= b << 8;
    for (var i = 0; i < 8; i++) {
      c = (c & 0x8000) != 0 ? ((c << 1) ^ 0x1021) & 0xFFFF : (c << 1) & 0xFFFF;
    }
  }
  return c;
}

int crc32(List<int> bytes) {
  var c = 0xFFFFFFFF;
  for (final b in bytes) {
    c ^= b;
    for (var i = 0; i < 8; i++) {
      c = (c & 1) != 0 ? (c >> 1) ^ 0xEDB88320 : c >> 1;
    }
  }
  return c ^ 0xFFFFFFFF;
}

class Frame {
  const Frame(this.kind, this.seq, this.payload);
  final int kind;
  final int seq;
  final Uint8List payload;

  Uint8List encode() {
    if (payload.length > maxPayload) throw RangeError('payload too long');
    final f = Uint8List(payload.length + 5)
      ..[0] = kind
      ..[1] = seq
      ..[2] = payload.length
      ..setAll(3, payload);
    final c = crc16(Uint8List.sublistView(f, 0, f.length - 2));
    f[f.length - 2] = c & 255;
    f[f.length - 1] = c >> 8;
    return f;
  }

  /// null if the frame is damaged
  static Frame? decode(Uint8List f) {
    final n = f.length;
    if (n < 5 || f[2] != n - 5) return null;
    if (crc16(Uint8List.sublistView(f, 0, n - 2)) != (f[n - 2] | f[n - 1] << 8)) return null;
    return Frame(f[0], f[1], Uint8List.fromList(Uint8List.sublistView(f, 3, n - 2)));
  }
}

/// One 4 KB page of raw signals. Times are Unix seconds with a fraction.
class RawSignals {
  RawSignals(this.seq, this.time);
  final int seq;
  final int time;

  /// light counts, 25 a second
  final List<(double, int)> ppg = [];

  /// acceleration in g, 25 a second
  final List<(double, double, double, double)> acc = [];

  /// microvolts, 250 a second
  final List<(double, int)> ecg = [];

  /// red and infrared light, 25 a second, only during a blood oxygen reading
  final List<(double, int, int)> redIr = [];

  /// null if the page is damaged
  static RawSignals? decode(Uint8List b) {
    if (b.length < RawPage.size) return null;
    final h = RawPage.unpack(b);
    if (h.magic != 0x31575253 || crc16(Uint8List.sublistView(b, 0, RawPage.size - 2)) != h.crc16) return null;
    if (b.length < RawPage.size + h.used) return null;
    final body = Uint8List.sublistView(b, RawPage.size, RawPage.size + h.used);
    if (crc32(body) != h.crc32) return null;
    final v = ByteData.sublistView(body), out = RawSignals(h.seq, h.time), zero = h.time + (h.uptimeMs % 1000) / 1000;
    var i = 0;
    while (i < body.length) {
      if (i + 4 > body.length) return null;
      final kind = body[i], n = body[i + 1], dt = v.getInt16(i + 2, Endian.little);
      final size = switch (kind) {
        RawKind.ppg => 4,
        RawKind.acc => 6,
        RawKind.ecg => 2,
        RawKind.redIr => 8,
        _ => 0,
      };
      i += 4;
      if (size == 0 || i + n * size > body.length) return null;
      for (var k = 0; k < n; k++, i += size) {
        final t = zero + (dt + k * (kind == RawKind.ecg ? 4 : 40)) / 1000;
        switch (kind) {
          case RawKind.ppg:
            out.ppg.add((t, v.getUint32(i, Endian.little)));
          case RawKind.acc:
            double g(int o) => v.getInt16(i + o, Endian.little) / 4096;
            out.acc.add((t, g(0), g(2), g(4)));
          case RawKind.redIr:
            out.redIr.add((t, v.getUint32(i, Endian.little), v.getUint32(i + 4, Endian.little)));
          default:
            out.ecg.add((t, v.getInt16(i, Endian.little)));
        }
      }
    }
    return out;
  }
}
