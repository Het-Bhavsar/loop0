import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'dart:math' as math;
import 'dart:typed_data';

import 'package:loop0/loop0.dart';
import 'package:loop0_app/model/radio.dart';

/// The whole firmware of the band on this computer, with made-up chips, a made-up radio and a made-up wearer: firmware/tests, make whole.
/// The messages are explained in whole_band.c.
class WholeBand implements BandRadio {
  WholeBand(this.folder, {this.speed = 20, required this.start});
  final Directory folder;

  /// how many times faster than real time
  final int speed;

  /// the true time when it starts
  final DateTime start;
  late Process _process;
  final Stopwatch _wall = Stopwatch();
  Duration _skipped = Duration.zero;
  final Map<String, List<Completer<Uint8List>>> _waiting = {};
  final List<String> restarts = [];
  _WholeLink? _up;

  /// The time on a phone next to it.
  DateTime now() => start.add(_skipped + _wall.elapsed * speed);

  Future<void> begin({Uint8List? firmware}) async {
    folder.createSync(recursive: true);
    if (firmware != null) File('${folder.path}/firmware').writeAsBytesSync(firmware);
    _process = await Process.start('../../firmware/tests/whole_band', [folder.path, '$speed'], environment: Platform.environment.containsKey('LOOP0_LOUD') ? {'LOOP0_LOUD': '1'} : null);
    _wall.start();
    _process.stderr.transform(utf8.decoder).listen(stderr.write);
    var b = Uint8List(0);
    _process.stdout.listen((d) {
      b = Uint8List.fromList([...b, ...d]);
      var at = 0;
      while (b.length - at >= 2 && b.length - at >= 2 + (b[at] | b[at + 1] << 8)) {
        final n = b[at] | b[at + 1] << 8;
        _take(String.fromCharCode(b[at + 2]), Uint8List.fromList(Uint8List.sublistView(b, at + 3, at + 2 + n)));
        at += 2 + n;
      }
      b = Uint8List.fromList(Uint8List.sublistView(b, at));
    });
  }

  void _take(String kind, Uint8List b) {
    switch (kind) {
      case 'N':
        _up?.onFrame?.call(b);
      case 'U':
        _up?.onUpdate?.call(b);
      case 'R' || 'D':
        if (kind == 'R') restarts.add(utf8.decode(b));
        // whoever waits for an answer hears that the link is gone, as from a phone's Bluetooth
        for (final k in ['W', 'P', if (kind == 'R') 'C']) {
          _waiting.remove(k)?.forEach((c) => c.complete(Uint8List.fromList([k == 'W' ? 255 : 0])));
        }
        final l = _up;
        _up = null;
        l?.onClose?.call();
      case 'H' || 'B':
        break;
      default:
        final w = _waiting[kind];
        if (w != null && w.isNotEmpty) w.removeAt(0).complete(b);
    }
  }

  void put(String kind, [List<int> b = const []]) => _process.stdin.add([(b.length + 1) & 255, (b.length + 1) >> 8, kind.codeUnitAt(0), ...b]);
  Future<Uint8List> ask(String kind, List<int> b, String reply) {
    final c = Completer<Uint8List>();
    (_waiting[reply] ??= []).add(c);
    put(kind, b);
    return c.future;
  }

  /// Changes what happens around the band: `world('wear 1')`. See world() in whole_band.c
  Future<String> world(String s) async {
    final r = utf8.decode(await ask('t', utf8.encode(s), 'T'));
    if (r.startsWith('unknown')) throw ArgumentError(r);
    return r;
  }

  /// Lets time pass, as fast as this computer can.
  Future<void> skip(Duration d) async {
    _wall.stop();
    await world('skip ${d.inMilliseconds / 1000}');
    _skipped += d;
    _wall.start();
  }

  Future<Map<String, double>> status() async => {
    for (final x in (await world('status')).split(' '))
      if (x.split('=') case [final k, final v]) k: double.parse(v),
  };

  /// ends the program and says what it ended with: 0 when no rule was broken
  Future<int> end() async {
    await _process.stdin.close();
    return _process.exitCode.timeout(const Duration(seconds: 20));
  }

  /// which phone this is; the band knows one
  int phone = 1;
  @override
  Future<RadioState> prepare() async => RadioState.ready;
  @override
  Stream<FoundBand> search() => Stream.value(const FoundBand('whole', -45));
  @override
  BandLink band(String id) => _WholeLink(this);
}

class _WholeLink implements BandLink {
  _WholeLink(this.band);
  final WholeBand band;
  void Function(Uint8List)? onFrame, onUpdate;
  void Function()? onClose;
  bool _linked = false;

  @override
  Future<void> link() async {
    if (_linked) return;
    for (var i = 0; i < 100; i++) {
      if ((await band.ask('c', [band.phone], 'C'))[0] == 1) {
        band._up = this;
        _linked = true;
        return;
      }
      await Future<void>.delayed(const Duration(milliseconds: 30));
    }
    throw StateError('no band in reach');
  }

  @override
  Future<void> open(void Function(Uint8List) onFrame, void Function() onClose) async {
    await link();
    if ((await band.ask('p', [band.phone], 'P'))[0] != 1) throw StateError('pairing refused');
    this.onFrame = onFrame;
    this.onClose = () {
      _linked = false;
      onClose();
    };
    band.put('n', [1]);
  }

  @override
  Future<void> send(Uint8List f) async {
    if (onFrame == null || !_linked) throw StateError('no connection');
    final e = (await band.ask('w', f, 'W'))[0];
    if (e != 0) throw StateError('write refused: $e');
  }

  @override
  Future<void> close() async {
    if (!_linked) return;
    _linked = false;
    if (band._up == this) band._up = null;
    band.put('d');
  }

  @override
  UpdateLink get update => _WholeUpdate(this);
}

class _WholeUpdate implements UpdateLink {
  _WholeUpdate(this.link);
  final _WholeLink link;
  @override
  int get packet => 244;
  @override
  Future<void> open(void Function(Uint8List bytes) onData) async => link.onUpdate = onData;
  @override
  Future<void> send(Uint8List b) async {
    if (!link._linked) throw StateError('no connection');
    link.band.put('u', b.sublist(0, math.min(b.length, packet)));
  }
}
