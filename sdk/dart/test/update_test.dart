import 'dart:convert';
import 'dart:typed_data';

import 'package:loop0/loop0.dart';
import 'package:test/test.dart';

import 'fake_update_band.dart';

String _hex(List<int> b) => b.map((x) => x.toRadixString(16).padLeft(2, '0')).join();
Uint8List _un(String h) => Uint8List.fromList([for (var i = 0; i < h.length; i += 2) int.parse(h.substring(i, i + 2), radix: 16)]);
Matcher _fails(String code, {int? rc}) => throwsA(isA<UpdateError>().having((e) => e.code, 'code', code).having((e) => e.rc, 'rc', rc));

void main() {
  test('SHA-256: the published examples, and every length around a block', () {
    for (final (text, want) in [
      ('', 'e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855'),
      ('abc', 'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad'),
      ('abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq', '248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1'),
      ('a' * 1000000, 'cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0'),
    ]) {
      expect(_hex(sha256(utf8.encode(text))), want);
    }
    // Python: hashlib.sha256(b"".join(hashlib.sha256(b"x" * n).digest() for n in range(200))).hexdigest()
    expect(
      _hex(sha256(Uint8List.fromList([for (var n = 0; n < 200; n++) ...sha256(Uint8List(n)..fillRange(0, n, 120))]))),
      'f5e61141898898cdabae3590cb32e1901b40bdc59952302926213a44c105c129',
    );
  });

  test('CBOR: the examples of RFC 8949', () {
    for (final (hex, value) in <(String, Object?)>[
      ('00', 0),
      ('17', 23),
      ('1818', 24),
      ('1903e8', 1000),
      ('1a000f4240', 1000000),
      ('1b000000e8d4a51000', 1000000000000),
      ('20', -1),
      ('3903e7', -1000),
      ('f4', false),
      ('f5', true),
      ('f6', null),
      ('4401020304', Uint8List.fromList([1, 2, 3, 4])),
      ('62c3bc', '\u00fc'),
      ('83010203', [1, 2, 3]),
      (
        'a26161016162820203',
        {
          'a': 1,
          'b': [2, 3],
        },
      ),
    ]) {
      expect(cborDecode(_un(hex)), value, reason: hex);
      expect(_hex(cborEncode(value)), hex);
    }
    // without a length in front, as Zephyr writes them
    expect(cborDecode(_un('bf61610161629f0203ffff')), {
      'a': 1,
      'b': [2, 3],
    });
    expect(cborDecode(_un('5f42010243030405ff')), [1, 2, 3, 4, 5]);
    for (final bad in ['', '18', '4401', 'bf6161ff', '9f01', 'ff', 'a1', '0000', '1c', '5affffffff', '9bffffffffffffffff', '81' * 40, 'f97c00']) {
      expect(() => cborDecode(_un(bad)), throwsFormatException, reason: bad);
    }
  });

  group('the file', () {
    test('signed by imgtool: version, size and hash', () {
      final f = FirmwareFile.parse(signedByImgtool);
      expect(('${f.version}', f.size), ('1.2.3.45', 383));
      expect(_hex(f.hash), '8924e9088db2f99b284832b987120ad8e671161ca112d55e7e954147f255e223');
      expect(_hex(f.sha), '1221e71af47c35224677b0fafcb8167bbd4e0468baf7d402af1b397fc3720e9e');
      expect(FirmwareVersion.parse('1.2.3.45'), f.version);
      expect(FirmwareVersion.parse('1.2.3')!.compareTo(f.version), lessThan(0));
      expect(FirmwareVersion.parse('<???>'), isNull);
    });
    test('anything else is refused', () {
      final good = makeImage(size: 500);
      expect('${FirmwareFile.parse(good).version}', '0.13.0');
      for (var n = 0; n < good.length; n++) {
        expect(() => FirmwareFile.parse(Uint8List.sublistView(good, 0, n)), throwsFormatException, reason: 'cut off at $n');
      }
      for (final at in [0, 13, 20, 40, 300, good.length - 50, good.length - 20]) {
        expect(() => FirmwareFile.parse(Uint8List.fromList(good)..[at] ^= 1), throwsFormatException, reason: 'changed at $at');
      }
      expect(() => FirmwareFile.parse(Uint8List.fromList([...good, 0])), throwsFormatException);
      expect(() => FirmwareFile.parse(Uint8List.fromList(utf8.encode('<html>not a firmware file, but a page</html>'))), throwsFormatException);
      final open = Uint8List.fromList(good.sublist(0, good.length - 12))..[532 + 2] = 40;
      expect(() => FirmwareFile.parse(open), throwsA(isA<FormatException>().having((e) => e.message, 'message', contains('not signed'))));
    });
  });

  group('sending', () {
    late FakeUpdateBand band;
    final file = FirmwareFile.parse(makeImage());
    setUp(() => band = FakeUpdateBand());
    Future<BandUpdater> connect({int packet = 244}) async {
      final u = BandUpdater(FakeUpdateLink(band, packet: packet), timeout: const Duration(milliseconds: 60));
      await u.open();
      return u;
    }

    test('sent, tried, restarted, kept', () async {
      final u = await connect(), seen = <int>[];
      expect((await u.state()).single.version, '0.12.0');
      await u.upload(file, onProgress: (n, _) => seen.add(n));
      expect(seen.last, file.size);
      expect(band.slots[1], file.bytes);
      final s = (await u.state())[1];
      expect((s.isSame(file), s.active, s.pending), (true, false, false));
      await u.test(file);
      expect((await u.state())[1].pending, isTrue);
      await u.restart();
      final after = await (await connect()).state();
      expect((after[0].isSame(file), after[0].active, after[0].confirmed), (true, true, false), reason: 'on trial');
      band.keep();
      expect((await (await connect()).state())[0].confirmed, isTrue);
    });

    test('a phone that takes 20 bytes at a time, or 512', () async {
      for (final n in [20, 100, 512]) {
        band = FakeUpdateBand();
        await (await connect(packet: n)).upload(file);
        expect(band.slots[1], file.bytes, reason: '$n');
      }
    });

    test('a lost link: the rest follows, not the whole file again', () async {
      band.breakAt = 15000;
      final u = await connect(), first = <int>[], then = <int>[];
      await expectLater(u.upload(file, onProgress: (n, _) => first.add(n)), throwsA(isA<UpdateError>().having((e) => e.linkLost, 'linkLost', isTrue)));
      expect(first.last, lessThan(15000));
      await (await connect()).upload(file, onProgress: (n, _) => then.add(n));
      expect(then.first, greaterThanOrEqualTo(15000));
      expect(band.uploads, 1);
      expect(band.slots[1], file.bytes);
    });

    test('a lost answer is asked for again and nothing is written twice', () async {
      band.swallow = 2;
      await (await connect()).upload(file);
      expect(band.slots[1], file.bytes);
    });

    test('whoever waits hears at once that the link is gone', () async {
      band.swallow = 99;
      final u = BandUpdater(FakeUpdateLink(band));
      await u.open();
      final wait = expectLater(u.state(), _fails('LINK_FAILED'));
      await Future<void>.delayed(const Duration(milliseconds: 5));
      u.lost();
      await wait;
    });

    test('stopped by the person: the band keeps what it has', () async {
      final u = await connect();
      var n = 0;
      await expectLater(u.upload(file, stop: () => ++n > 20), _fails('STOPPED'));
      expect(band.got, greaterThan(3000));
      final from = <int>[];
      await u.upload(file, onProgress: (n, _) => from.add(n));
      expect(from.first, greaterThan(3000));
    });

    test('errors of the band', () async {
      final u = await connect();
      band.errorAt = 1000;
      await expectLater(u.upload(file), throwsA(isA<UpdateError>().having((e) => (e.code, e.group, e.rc), 'error', ('REFUSED', 1, 12))));
      expect(band.slots[1], isNull);
      band = FakeUpdateBand()..busy = true;
      final v = await connect();
      await expectLater(v.upload(file), _fails('BUSY', rc: 10));
      await expectLater(v.restart(), _fails('BUSY', rc: 10));
      await expectLater(v.test(file), throwsA(isA<UpdateError>().having((e) => e.rc, 'rc', 8)), reason: 'it does not have this one');
      expect(band.restarts, 0);
    });

    test('a firmware that is not kept: the band goes back at the next start', () async {
      final u = await connect();
      await u.upload(file);
      await u.test(file);
      await u.restart();
      expect((await (await connect()).state())[0].isSame(file), isTrue);
      band.restart(); // it failed before it was kept
      final s = await (await connect()).state();
      expect((s[0].version, s[0].confirmed, s[1].isSame(file)), ('0.12.0', true, true));
    });
  });
}
