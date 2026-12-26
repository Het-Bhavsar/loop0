import 'dart:async';
import 'dart:convert';
import 'dart:typed_data';

import 'package:loop0/loop0.dart';

/// 200 bytes signed with MCUboot's own imgtool: version 1.2.3+45, a throw-away P-256 key.
final Uint8List signedByImgtool = base64.decode(
  'PbjzlgAAAAAgAAAAyAAAAAAAAAABAgMALQAAAAAAAAAABw4VHCMqMTg/Rk1UW2JpcHd+hYyTmqGor7a9xMvS2eDn7vX8AwoRGB8mLTQ7QklQV15lbHN6gYiPlp2kq7K5wMfO1dzj6vH4/wYNFBsi'
  'KTA3PkVMU1phaG92fYSLkpmgp661vMPK0djf5u30+wIJEBceJSwzOkFIT1ZdZGtyeYCHjpWco6qxuL/GzdTb4unw9/4FDBMaISgvNj1ES1JZYGdudXyDipGYn6attLvCydDX3uXs8/oBCA8WHSQr'
  'MjlAR05VXGNqcQdplwAQACAAiSTpCI2y+ZsoSDK5hxIK2OZxFhyhEtVefpVBR/JV4iMBACAA0xiBHh7aDVjM7VYtBjNz6+Yu6p5j84M7hkvgc56+E+MiAEcAMEUCIQCeio7tGvO/x3aZiGeJ+1Oj'
  '64M1N08Rcoh4SgQzbqCNmQIgFcYISiRFs25Rykczlo6ez1x82lgvVUUk6Qk5XzublKs=',
);

/// An image with the right shape and hash. Its signature is made up: only the band can check one.
Uint8List makeImage({int major = 0, int minor = 13, int revision = 0, int build = 0, int size = 40000}) {
  final head = ByteData(32)
    ..setUint32(0, 0x96f3b83d, Endian.little)
    ..setUint16(8, 32, Endian.little)
    ..setUint32(12, size, Endian.little)
    ..setUint8(20, major)
    ..setUint8(21, minor)
    ..setUint16(22, revision, Endian.little)
    ..setUint32(24, build, Endian.little);
  final body = Uint8List.fromList([...head.buffer.asUint8List(), for (var i = 0; i < size; i++) i * 31 >> 3 & 255]);
  return Uint8List.fromList([...body, 0x07, 0x69, 4 + 36 + 12, 0, 0x10, 0, 32, 0, ...sha256(body), 0x22, 0, 8, 0, 1, 2, 3, 4, 5, 6, 7, 8]);
}

/// The update side of a band, written after Zephyr's img_mgmt.c and firmware/app/src/update.c. Not the real thing: that one needs a chip.
class FakeUpdateBand {
  FakeUpdateBand({Uint8List? runs}) {
    slots[0] = runs ?? makeImage(minor: 12);
  }

  /// what runs, and what is next to it
  final List<Uint8List?> slots = [null, null];
  bool trial = false, pending = false;

  /// on trial firmware is kept by the band itself after a while; false: it falls over first
  bool keeps = true;

  /// the band refuses while the battery is low or a reading runs
  bool busy = false;

  /// answers the piece at this place in the file with an error, once
  int errorAt = -1;

  /// the connection breaks once this much of the file is there, once
  int breakAt = -1;

  /// answers to throw away
  int swallow = 0;

  /// time one write takes
  Duration? pace;
  int writes = 0, uploads = 0, restarts = 0;
  void Function()? onRestart, onBreak;

  /// upload under way: outlives a lost link, not a restart
  Uint8List _part = Uint8List(0);
  int _size = 0, got = 0;
  List<int> _sha = const [];
  int notify = 20;
  FakeUpdateLink? _to;

  static List<int> _open(Map<String, Object?> m) => [
    0xbf, // Zephyr's CBOR writer sends maps and lists without a length in front
    for (final e in m.entries) ...[
      ...cborEncode(e.key),
      ...switch (e.value) {
        final List<Map<String, Object?>> l => [0x9f, for (final x in l) ..._open(x), 0xff],
        final v => cborEncode(v),
      },
    ],
    0xff,
  ];

  Map<String, Object?> _err(int rc) => {
    'err': {'group': 1, 'rc': rc},
  };

  Map<String, Object?> _state() => {
    'images': [
      for (final (i, s) in slots.indexed)
        if (s != null)
          {
            'slot': i,
            'version': '${FirmwareFile.parse(s).version}',
            'hash': FirmwareFile.parse(s).hash,
            'bootable': true,
            'pending': i == 1 && pending,
            'confirmed': i == 0 ? !trial : trial,
            'active': i == 0,
            'permanent': false,
          },
    ],
    'splitStatus': 0,
  };

  Map<String, Object?> _upload(Map<Object?, Object?> q) {
    final off = q['off']! as int, data = q['data']! as Uint8List;
    if (off == 0) {
      if (data.length < 32) return _err(23);
      if (ByteData.sublistView(data).getUint32(0, Endian.little) != 0x96f3b83d) return _err(24);
      if (pending) return _err(9);
      if (_size > 0 && got > 0 && '${q['sha']}' == '$_sha') return {'off': got}; // knows the file: go on from here
      if (busy) return {'rc': 10};
      uploads++;
      _size = q['len']! as int;
      _sha = q['sha']! as Uint8List;
      _part = Uint8List(_size);
      got = 0;
    } else if (off != got || _size == 0) {
      return {'off': got};
    }
    if (errorAt >= 0 && off >= errorAt) {
      errorAt = -1;
      return _err(12);
    }
    _part.setAll(off, data);
    got += data.length;
    final now = got;
    if (got == _size) {
      slots[1] = _part;
      _size = got = 0;
    }
    return {'off': now};
  }

  /// The next start: MCUboot swaps a firmware in that is marked for a trial, or takes one back that was not kept.
  void restart() {
    restarts++;
    _size = got = 0;
    if (pending || trial) slots.setAll(0, [slots[1], slots[0]]);
    trial = pending;
    pending = false;
  }

  /// what the band does once it has run for 30 s with a paired phone
  void keep() => trial = false;

  void _take(FakeUpdateLink from, Uint8List f) {
    final h = ByteData.sublistView(f), op = f[0] & 7, group = h.getUint16(4), id = f[7], q = cborDecode(Uint8List.sublistView(f, 8)) as Map;
    assert(f[0] >> 3 == 1, 'version 2');
    var a = <String, Object?>{'rc': 8};
    switch ((op, group, id)) {
      case (0, 1, 0):
        a = _state();
      case (2, 1, 0):
        final i = slots.indexWhere((s) => s != null && '${FirmwareFile.parse(s).hash}' == '${q['hash']}');
        if (i != 1) {
          a = _err(8);
        } else {
          pending = true;
          a = _state();
        }
      case (2, 1, 1):
        a = _upload(q);
      case (2, 0, 5):
        a = busy ? {'rc': 10} : {};
        if (!busy) {
          scheduleMicrotask(() {
            restart();
            onRestart?.call();
          });
        }
    }
    if (breakAt >= 0 && got >= breakAt) {
      breakAt = -1;
      from.up = false;
      onBreak?.call();
      return;
    }
    if (swallow > 0) {
      swallow--;
      return;
    }
    final body = _open(a), out = Uint8List.fromList([f[0] + 1, 0, body.length >> 8, body.length & 255, f[4], f[5], f[6], f[7], ...body]);
    for (var i = 0; i < out.length; i += notify) {
      from.data?.call(Uint8List.sublistView(out, i, i + notify > out.length ? out.length : i + notify));
    }
  }
}

class FakeUpdateLink implements UpdateLink {
  FakeUpdateLink(this.band, {this.packet = 244});
  final FakeUpdateBand band;
  @override
  int packet;
  bool up = true;
  void Function(Uint8List)? data;
  Uint8List _in = Uint8List(0);

  @override
  Future<void> open(void Function(Uint8List bytes) onData) async {
    if (!up) throw StateError('no connection');
    data = onData;
    band._to = this;
  }

  @override
  Future<void> send(Uint8List bytes) async {
    if (!up) throw StateError('no connection');
    if (bytes.length > packet) throw ArgumentError('longer than one write');
    if (band.pace case final p?) await Future<void>.delayed(p);
    if (!up) throw StateError('no connection');
    band.writes++;
    _in = Uint8List.fromList([..._in, ...bytes]);
    if (_in.length < 8 || _in.length < 8 + ByteData.sublistView(_in).getUint16(2)) return;
    final f = _in;
    _in = Uint8List(0);
    scheduleMicrotask(() => identical(band._to, this) ? band._take(this, f) : null);
  }
}
