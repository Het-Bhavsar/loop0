import 'dart:math' as math;
import 'dart:typed_data';

// FIPS 180-4. Written here so that this SDK needs no other package.

/// The first 32 bits behind the point of the square roots (first 8 primes) and cube roots (first 64 primes), worked out once.
final (Uint32List, Uint32List) _constants = () {
  final primes = <int>[];
  for (var n = 2; primes.length < 64; n++) {
    if (primes.every((p) => n % p != 0)) primes.add(n);
  }
  // floor(root(p) * 2^32) with whole numbers, so no rounding of a double gets in
  int bits(int p, int power) {
    final want = BigInt.from(p) << 32 * power;
    var r = BigInt.from((math.pow(p, 1 / power) * 4294967296).floor());
    while (r.pow(power) > want) {
      r -= BigInt.one;
    }
    while ((r + BigInt.one).pow(power) <= want) {
      r += BigInt.one;
    }
    return (r & BigInt.from(0xffffffff)).toInt();
  }

  return (Uint32List.fromList([for (final p in primes.take(8)) bits(p, 2)]), Uint32List.fromList([for (final p in primes) bits(p, 3)]));
}();

Uint8List sha256(Uint8List data) {
  final (start, k) = _constants;
  final h = Uint32List.fromList(start), w = Uint32List(64);
  final padded = Uint8List((data.length + 9 + 63) ~/ 64 * 64)
    ..setAll(0, data)
    ..[data.length] = 0x80;
  final d = ByteData.sublistView(padded)..setUint32(padded.length - 8, data.length >> 29);
  d.setUint32(padded.length - 4, data.length << 3 & 0xffffffff);
  int turn(int x, int n) => (x >> n | x << 32 - n) & 0xffffffff;
  for (var at = 0; at < padded.length; at += 64) {
    for (var i = 0; i < 16; i++) {
      w[i] = d.getUint32(at + 4 * i);
    }
    for (var i = 16; i < 64; i++) {
      final a = w[i - 15], b = w[i - 2];
      w[i] = w[i - 16] + (turn(a, 7) ^ turn(a, 18) ^ a >> 3) + w[i - 7] + (turn(b, 17) ^ turn(b, 19) ^ b >> 10);
    }
    var [a, b, c, e4, e, f, g, last] = h;
    for (var i = 0; i < 64; i++) {
      final t = last + (turn(e, 6) ^ turn(e, 11) ^ turn(e, 25)) + (e & f ^ ~e & 0xffffffff & g) + k[i] + w[i];
      final u = (turn(a, 2) ^ turn(a, 13) ^ turn(a, 22)) + (a & b ^ a & c ^ b & c);
      (last, g, f, e, e4, c, b, a) = (g, f, e, (e4 + t) & 0xffffffff, c, b, a, (t + u) & 0xffffffff);
    }
    for (final (i, v) in [a, b, c, e4, e, f, g, last].indexed) {
      h[i] += v;
    }
  }
  final out = ByteData(32);
  for (var i = 0; i < 8; i++) {
    out.setUint32(4 * i, h[i]);
  }
  return out.buffer.asUint8List();
}
