import 'dart:async';
import 'dart:convert';
import 'dart:math' as math;
import 'dart:typed_data';

import 'sha256.dart';

// New firmware over Bluetooth. The band runs MCUboot and Zephyr's MCUmgr; this speaks their protocol, SMP version 2.
// The file is an MCUboot image as `west build --sysbuild` writes it (*.signed.bin). The band checks its signature, not we.

/// The Bluetooth service for updates, and its one characteristic: write without response, and notify. Only for a paired phone.
const String uuidSmpService = '8d53dc1d-1db7-4cd6-868b-8a527460aa84';
const String uuidSmp = 'da2e7828-fbce-4e01-ae9e-261174997c48';

/// Carries bytes to and from the update service of one band.
abstract interface class UpdateLink {
  /// how many bytes fit into one write
  int get packet;
  Future<void> open(void Function(Uint8List bytes) onData);
  Future<void> send(Uint8List bytes);
}

/// [code]: BUSY (battery under 30 % and not on the charger, or a reading runs), REFUSED (the band's own reason is in [group] and [rc]),
/// NOT_SUPPORTED (this band has no boot loader for updates), TIMEOUT, LINK_FAILED ([cause] has the transport's error), BAD_ANSWER or STOPPED.
class UpdateError implements Exception {
  const UpdateError(this.code, {this.group, this.rc, this.cause});
  final String code;
  final int? group, rc;
  final Object? cause;

  /// true when trying again later goes on where it stopped
  bool get linkLost => code == 'TIMEOUT' || code == 'LINK_FAILED';
  @override
  String toString() => 'UpdateError($code${rc == null ? '' : ', group ${group ?? '-'}, rc $rc'})';
}

class FirmwareVersion implements Comparable<FirmwareVersion> {
  const FirmwareVersion(this.major, this.minor, this.revision, this.build);
  final int major, minor, revision, build;

  /// As the band writes it: 0.13.0, or 0.13.0.4 with a build number.
  static FirmwareVersion? parse(String s) {
    final p = s.split(RegExp(r'[.+]')).map(int.tryParse).toList();
    if (p.length < 3 || p.length > 4 || p.contains(null)) return null;
    return FirmwareVersion(p[0]!, p[1]!, p[2]!, p.length > 3 ? p[3]! : 0);
  }

  @override
  int compareTo(FirmwareVersion o) {
    for (final (a, b) in [(major, o.major), (minor, o.minor), (revision, o.revision), (build, o.build)]) {
      if (a != b) return a.compareTo(b);
    }
    return 0;
  }

  @override
  bool operator ==(Object other) => other is FirmwareVersion && compareTo(other) == 0;
  @override
  int get hashCode => Object.hash(major, minor, revision, build);
  @override
  String toString() => '$major.$minor.$revision${build == 0 ? '' : '.$build'}';
}

bool _same(List<int> a, List<int> b) {
  if (a.length != b.length) return false;
  for (var i = 0; i < a.length; i++) {
    if (a[i] != b[i]) return false;
  }
  return true;
}

/// An MCUboot image file: header, program, then a list of type-length-value entries with its SHA-256 and its signature.
class FirmwareFile {
  FirmwareFile._(this.bytes, this.version, this.hash) : sha = sha256(bytes);

  /// Throws [FormatException] for a file that is not an MCUboot image, is cut off, or was changed on the way.
  factory FirmwareFile.parse(Uint8List bytes) {
    Never no(String why) => throw FormatException('Not a firmware file: $why');
    if (bytes.length < 32) no('too short');
    final d = ByteData.sublistView(bytes);
    int u16(int at) => at + 2 <= bytes.length ? d.getUint16(at, Endian.little) : no('cut off');
    int u32(int at) => d.getUint32(at, Endian.little);
    if (u32(0) != 0x96f3b83d) no('wrong start');
    final header = u16(8), protected = u16(10), end = header + u32(12);
    if (header < 32 || end <= header || end > bytes.length) no('cut off');
    var at = end;
    if (protected > 0) {
      if (u16(at) != 0x6908 || u16(at + 2) != protected) no('broken list');
      at += protected;
    }
    if (u16(at) != 0x6907) no('no list of entries');
    final signed = at, stop = at + u16(at + 2);
    if (stop > bytes.length) no('cut off');
    if (stop < bytes.length) no('something follows after its end');
    Uint8List? hash;
    var signature = false;
    for (at += 4; at < stop;) {
      final type = u16(at), n = u16(at + 2);
      if (at + 4 + n > stop) no('broken list');
      if (type == 0x10) {
        if (n != 32 || hash != null) no('broken hash');
        hash = Uint8List.fromList(Uint8List.sublistView(bytes, at + 4, at + 4 + n));
      }
      signature = signature || (type >= 0x20 && type <= 0x24);
      at += 4 + n;
    }
    if (hash == null) no('no hash');
    if (!_same(sha256(Uint8List.sublistView(bytes, 0, signed)), hash)) no('it is damaged');
    if (!signature) no('it is not signed');
    return FirmwareFile._(bytes, FirmwareVersion(bytes[20], bytes[21], u16(22), u32(24)), hash);
  }

  final Uint8List bytes;
  final FirmwareVersion version;

  /// what the band calls this firmware
  final Uint8List hash;

  /// SHA-256 of the whole file. The band uses it to know a half-sent file again.
  final Uint8List sha;
  int get size => bytes.length;
}

/// A firmware the band holds. The one with [active] runs. One that runs without [confirmed] is on trial: at the next start the band goes back to the other.
class FirmwareSlot {
  const FirmwareSlot({required this.slot, required this.version, required this.hash, this.active = false, this.confirmed = false, this.pending = false});
  final int slot;
  final String version;
  final Uint8List hash;
  final bool active, confirmed, pending;
  bool isSame(FirmwareFile f) => _same(hash, f.hash);
}

/// Talks to the update service of one connected band. One request at a time.
class BandUpdater {
  BandUpdater(this._link, {this.timeout = const Duration(seconds: 10)});
  final UpdateLink _link;

  /// Longest wait for one answer. The band may have to clear flash memory first.
  final Duration timeout;
  static const int _image = 1, _os = 0, _read = 0, _write = 2;
  int _seq = math.Random().nextInt(256);
  Uint8List _in = Uint8List(0);
  (int, Completer<Map<String, Object?>>)? _waiting;

  Future<void> open() async {
    _in = Uint8List(0);
    try {
      await _link.open(_receive).timeout(const Duration(seconds: 60));
    } on UpdateError {
      rethrow;
    } on TimeoutException {
      throw const UpdateError('TIMEOUT');
    } catch (e) {
      throw UpdateError('LINK_FAILED', cause: e);
    }
  }

  /// Call it when the connection is gone: whoever waits gets LINK_FAILED at once.
  void lost() {
    final w = _waiting?.$2;
    if (w != null && !w.isCompleted) w.completeError(const UpdateError('LINK_FAILED'));
  }

  /// An answer may come in several pieces: the header says how long it is.
  void _receive(Uint8List bytes) {
    _in = Uint8List.fromList([..._in, ...bytes]);
    while (_in.length >= 8) {
      final h = ByteData.sublistView(_in), n = 8 + h.getUint16(2), w = _waiting;
      if ((_in[0] & 7) != 1 && (_in[0] & 7) != 3) {
        _in = Uint8List(0); // not the start of an answer: a piece got lost. The request runs into its time limit and is sent again
        return;
      }
      if (_in.length < n) return;
      final body = Uint8List.sublistView(_in, 8, n), key = (_in[0] & 7) << 32 | h.getUint32(4);
      _in = Uint8List.fromList(Uint8List.sublistView(_in, n));
      if (w == null || w.$1 != key || w.$2.isCompleted) continue; // late answer to a request that was given up
      try {
        w.$2.complete(body.isEmpty ? {} : (cborDecode(body) as Map).cast<String, Object?>());
      } catch (_) {
        w.$2.completeError(const UpdateError('BAD_ANSWER'));
      }
    }
  }

  Uint8List _frame(int op, int group, int id, Uint8List body) {
    final f = Uint8List(8 + body.length), d = ByteData.sublistView(f);
    f[0] = op | 1 << 3; // version 2
    d.setUint16(2, body.length);
    d.setUint16(4, group);
    f[6] = _seq;
    f[7] = id;
    f.setAll(8, body);
    return f;
  }

  Future<Map<String, Object?>> _request(int op, int group, int id, Map<String, Object?> body, {int tries = 1}) async {
    for (var left = tries; ; left--) {
      _seq = (_seq + 1) & 255;
      final done = Completer<Map<String, Object?>>(), f = _frame(op, group, id, cborEncode(body));
      done.future.ignore();
      _in = Uint8List(0);
      _waiting = ((op + 1) << 32 | group << 16 | _seq << 8 | id, done);
      try {
        // the band puts pieces together, so a long request may go out in several writes
        for (var i = 0; i < f.length; i += _link.packet) {
          await _link.send(Uint8List.sublistView(f, i, math.min(f.length, i + _link.packet))).timeout(timeout);
        }
        final a = await done.future.timeout(timeout);
        if (a['err'] case {'group': final int g, 'rc': final int rc}) throw UpdateError('REFUSED', group: g, rc: rc);
        switch (a['rc']) {
          case null || 0:
            return a;
          case 10:
            throw const UpdateError('BUSY', rc: 10);
          case 8:
            throw const UpdateError('NOT_SUPPORTED', rc: 8);
          case final int rc:
            throw UpdateError('REFUSED', rc: rc);
          default:
            throw const UpdateError('BAD_ANSWER');
        }
      } on TimeoutException {
        if (left <= 1) throw const UpdateError('TIMEOUT');
      } on UpdateError {
        rethrow;
      } catch (e) {
        throw UpdateError('LINK_FAILED', cause: e);
      } finally {
        _waiting = null;
      }
    }
  }

  List<FirmwareSlot> _slots(Map<String, Object?> a) {
    try {
      return [
        for (final m in (a['images']! as List).cast<Map<Object?, Object?>>())
          if ((m['image'] ?? 0) == 0)
            FirmwareSlot(
              slot: m['slot']! as int,
              version: m['version'] as String? ?? '',
              hash: m['hash'] as Uint8List? ?? Uint8List(0),
              active: m['active'] == true,
              confirmed: m['confirmed'] == true,
              pending: m['pending'] == true,
            ),
      ];
    } catch (_) {
      throw const UpdateError('BAD_ANSWER');
    }
  }

  /// What the band holds: the firmware that runs, and the one next to it.
  Future<List<FirmwareSlot>> state() async => _slots(await _request(_read, _image, 0, {}, tries: 3));

  /// Sends the file. After a lost link, call it again: the band says how much it has and the rest follows. [stop] is asked before every piece.
  Future<void> upload(FirmwareFile f, {void Function(int sent, int total)? onProgress, bool Function()? stop}) async {
    var off = 0, still = 0;
    do {
      if (stop?.call() ?? false) throw const UpdateError('STOPPED');
      final head = off == 0 ? {'image': 0, 'len': f.size, 'off': 0, 'sha': f.sha} : {'off': off};
      // what fits into one write next to the header; the first one has to carry the 32 bytes of the image header
      final room = math.max(_link.packet, 160) - 8 - cborEncode({...head, 'data': Uint8List(0)}).length - 2;
      final data = Uint8List.sublistView(f.bytes, off, math.min(f.size, off + room));
      final a = await _request(_write, _image, 1, {...head, 'data': data}, tries: 3), next = a['off'];
      if (next is! int || next < 0 || next > f.size) throw const UpdateError('BAD_ANSWER');
      still = next > off ? 0 : still + 1;
      if (still > 5) throw const UpdateError('BAD_ANSWER'); // it asks for the same piece again and again
      off = next;
      onProgress?.call(off, f.size);
    } while (off < f.size);
  }

  /// Asks the band to try this firmware at its next start.
  Future<void> test(FirmwareFile f) => _request(_write, _image, 0, {'hash': f.hash, 'confirm': false}, tries: 2);

  /// Starts the band again. It may be gone before it answers, so a lost link is a good sign here.
  Future<void> restart() async {
    try {
      await _request(_write, _os, 5, {});
    } on UpdateError catch (e) {
      if (!e.linkLost) rethrow;
    }
  }
}

// ---- CBOR, as much as the band speaks: whole numbers, bytes, text, lists, maps, true, false and null

Uint8List cborEncode(Object? v) {
  final o = BytesBuilder();
  void head(int major, int n) {
    if (n < 24) {
      o.addByte(major << 5 | n);
      return;
    }
    final size = n < 0x100 ? 0 : (n < 0x10000 ? 1 : (n < 0x100000000 ? 2 : 3));
    o.addByte(major << 5 | 24 + size);
    for (var i = (1 << size) - 1; i >= 0; i--) {
      o.addByte(n >> 8 * i & 255);
    }
  }

  void put(Object? v) {
    switch (v) {
      case null:
        o.addByte(0xf6);
      case bool():
        o.addByte(v ? 0xf5 : 0xf4);
      case int():
        v < 0 ? head(1, -1 - v) : head(0, v);
      case Uint8List():
        head(2, v.length);
        o.add(v);
      case String():
        final b = utf8.encode(v);
        head(3, b.length);
        o.add(b);
      case List():
        head(4, v.length);
        v.forEach(put);
      case Map():
        head(5, v.length);
        v.forEach((k, x) {
          put(k);
          put(x);
        });
      default:
        throw ArgumentError.value(v, 'v', 'no CBOR for this');
    }
  }

  put(v);
  return o.takeBytes();
}

/// Reads one value. Throws [FormatException] when it is cut off or is something the band never sends.
Object? cborDecode(Uint8List b) {
  var at = 0;
  const stop = Object();
  Never bad() => throw const FormatException('CBOR');
  int byte() => at < b.length ? b[at++] : bad();
  Object? value(int depth) {
    if (depth > 8) bad();
    final h = byte(), major = h >> 5, low = h & 31;
    if (h == 0xff) return stop;
    var n = low;
    final open = low == 31; // no length in front: it goes on until the stop byte
    if (low >= 24 && low <= 27) {
      n = 0;
      for (var i = 0; i < 1 << (low - 24); i++) {
        n = n << 8 | byte();
      }
      if (n < 0) bad();
    } else if (low >= 28 && (!open || major < 2 || major > 5)) {
      bad();
    }
    Object? item() {
      final v = value(depth + 1);
      return identical(v, stop) ? bad() : v;
    }

    Uint8List bytes() {
      if (open) {
        final all = BytesBuilder();
        for (var p = value(depth + 1); !identical(p, stop); p = value(depth + 1)) {
          all.add(switch (p) {
            Uint8List() => p,
            String() => utf8.encode(p),
            _ => bad(),
          });
        }
        return all.takeBytes();
      }
      if (n > b.length - at) bad();
      at += n;
      return Uint8List.fromList(Uint8List.sublistView(b, at - n, at));
    }

    switch (major) {
      case 0:
        return n;
      case 1:
        return -1 - n;
      case 2:
        return bytes();
      case 3:
        return utf8.decode(bytes());
      case 4:
        final out = <Object?>[];
        if (open) {
          for (var v = value(depth + 1); !identical(v, stop); v = value(depth + 1)) {
            out.add(v);
          }
        } else {
          if (n > b.length - at) bad();
          for (var i = 0; i < n; i++) {
            out.add(item());
          }
        }
        return out;
      case 5:
        final out = <Object?, Object?>{};
        if (open) {
          for (var k = value(depth + 1); !identical(k, stop); k = value(depth + 1)) {
            out[k] = item();
          }
        } else {
          if (n > b.length - at) bad();
          for (var i = 0; i < n; i++) {
            final k = item();
            out[k] = item();
          }
        }
        return out;
      case 7 when h >= 0xf4 && h <= 0xf7:
        return h < 0xf6 ? h == 0xf5 : null;
      default:
        bad();
    }
  }

  final v = value(0);
  return identical(v, stop) || at != b.length ? bad() : v;
}
