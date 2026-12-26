import 'dart:async';

import 'package:flutter/material.dart';

import '../model/app_model.dart';
import '../model/radio.dart';
import '../theme.dart';
import '../widgets.dart';
import '../words.dart';
import 'band.dart' show forgetHelp;

enum _Step { start, searching, mine, pairing, done, trouble }

/// First connection: find the band, let the person check that it is theirs, pair.
class PairScreen extends StatefulWidget {
  const PairScreen({super.key, required this.onDone, this.canClose = false});
  final VoidCallback onDone;
  final bool canClose;
  @override
  State<PairScreen> createState() => _PairScreenState();
}

class _PairScreenState extends State<PairScreen> {
  _Step _step = _Step.start;
  String _title = '', _text = '';

  /// offers the help for a band that still belongs to another phone
  bool _forget = false;
  final Set<String> _notMine = {};
  String? _id;
  BandLink? _link;
  Timer? _run;
  int _light = 0, _round = 0;
  late final AppModel _m = AppScope.read(context);

  @override
  void dispose() {
    _run?.cancel();
    _round++;
    if (_step == _Step.mine) unawaited(_link?.close());
    super.dispose();
  }

  void _go(_Step s) {
    if (!mounted) return;
    setState(() => _step = s);
    _run?.cancel();
    if (s == _Step.mine || s == _Step.searching || s == _Step.pairing) {
      _run = Timer.periodic(const Duration(milliseconds: 240), (_) => setState(() => _light++));
    }
  }

  void _fail(String title, String text, {bool forget = false}) {
    _title = title;
    _text = text;
    _forget = forget;
    _go(_Step.trouble);
  }

  Future<void> _search() async {
    final round = ++_round;
    _go(_Step.searching);
    if (widget.canClose) await _m.letGo(); // the band we have now, or it would not show up
    var state = RadioState.off;
    try {
      state = await _m.radio.prepare();
    } catch (_) {} // the Bluetooth library throws errors of its own
    if (!mounted || round != _round) return;
    if (state != RadioState.ready) {
      final (t, s) = radioProblem(state);
      return _fail(t, s);
    }
    // take the nearest band: listen a little longer once the first one is there
    FoundBand? best;
    final done = Completer<void>();
    Timer? more;
    final limit = Timer(const Duration(seconds: 20), () => done.isCompleted ? null : done.complete());
    final found = _m.radio.search().listen((f) {
      if (_notMine.contains(f.id)) return;
      if (best == null || f.strength > best!.strength) best = f;
      more ??= Timer(const Duration(milliseconds: 1500), () => done.isCompleted ? null : done.complete());
    }, onError: (Object _) => done.isCompleted ? null : done.complete());
    await done.future;
    limit.cancel();
    more?.cancel();
    await found.cancel();
    if (!mounted || round != _round) return;
    if (best == null) {
      return _fail(
        'No band found',
        'Take it off the charger, hold it close to the phone and look again. A band that is connected to another phone stays hidden.',
        forget: true,
      );
    }
    final l = _m.radio.band(best!.id);
    try {
      await l.link();
    } catch (_) {
      unawaited(l.close().catchError((_) {}));
      if (mounted && round == _round) _fail("That didn't connect", 'Hold the band close to the phone and look again.');
      return;
    }
    if (!mounted || round != _round) return unawaited(l.close().catchError((_) {}));
    _id = best!.id;
    _link = l;
    _go(_Step.mine);
  }

  Future<void> _pair() async {
    final round = ++_round;
    _go(_Step.pairing);
    try {
      await _m.pair(_id!, _link!);
      if (mounted && round == _round) _go(_Step.done);
    } catch (_) {
      unawaited(_link!.close().catchError((_) {}));
      if (mounted && round == _round) {
        _m.problem == null
            ? _fail(
                "That didn't pair",
                'If the band was paired before, remove LOOP\u00D8 in the Bluetooth settings of the phone and make the band forget its phone. Then look again.',
                forget: true,
              )
            : _fail('This band does not fit the app', _m.problem!);
      }
    }
  }

  void _other() {
    _notMine.add(_id!);
    unawaited(_link!.close().catchError((_) {}));
    unawaited(_search());
  }

  @override
  Widget build(BuildContext context) {
    final battery = _m.battery ?? 0;
    final (title, text) = switch (_step) {
      _Step.start => ('Hold the band\nnear your phone', 'Take it off the charger first. All four lights come on when it is ready.'),
      _Step.searching => ('Looking for your band', 'Keep it close to the phone.'),
      _Step.mine => ('Is one light running\ndown the bar?', 'If another band is doing it instead, move closer and look again.'),
      _Step.pairing => ('Pairing', 'If your phone asks whether to pair, allow it. That keeps your data between the two of you.'),
      _Step.done => ('Your band is connected', 'The lights now show its battery. Ready needs seven nights on your wrist before it gives a score.'),
      _Step.trouble => (_title, _text),
    };
    final lights = [
      for (var i = 0; i < 4; i++)
        switch (_step) {
          _Step.start || _Step.trouble => true,
          _Step.searching => false,
          _Step.mine || _Step.pairing => _light % 4 == i,
          _Step.done => battery > i * 25,
        },
    ];
    return Scaffold(
      body: PageBody(
        children: [
          Stack(
            children: [
              SizedBox(
                height: BandPicture.height(context, 500, 326),
                width: double.infinity,
                child: BandPicture(
                  left: -186,
                  top: 52,
                  width: 640,
                  lights: lights,
                  label: 'The end of the band: black knit in a dark frame, with four small lights',
                ),
              ),
              Padding(
                padding: EdgeInsets.fromLTRB(24, 24 + MediaQuery.paddingOf(context).top, 14, 0),
                child: Row(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    const NameMark(height: 16),
                    const Spacer(),
                    if (widget.canClose && _step != _Step.done)
                      Transform.translate(
                        offset: const Offset(0, -12),
                        child: Tap(
                          label: 'Close',
                          onTap: () {
                            Navigator.of(context).pop();
                            _m.start();
                          },
                          child: const SizedBox.square(
                            dimension: Gap.touch,
                            child: Center(child: LineIcon(IconPaths.close, weight: 2)),
                          ),
                        ),
                      ),
                  ],
                ),
              ),
            ],
          ),
          Side(
            top: 30,
            child: Semantics(header: true, liveRegion: true, child: Text(title, style: Type.display(32, 38, spacing: -0.5))),
          ),
          Side(
            top: 10,
            child: Text(text, style: Type.body(17, 25, color: Tone.soft)),
          ),
          const Spacer(),
          const SizedBox(height: 8),
          SizedBox(
            height: Gap.touch,
            child: switch (_step) {
              _Step.start || _Step.trouble when !widget.canClose => Center(
                child: TextLink('No band yet? Look around with a made-up one', onTap: () => _m.onSwitch?.call(true)),
              ),
              _Step.mine => Center(child: TextLink('Not mine, look again', onTap: _other)),
              _Step.trouble when _forget => Center(child: TextLink('How the band forgets its phone', onTap: () => forgetHelp(context))),
              _ => null,
            },
          ),
          Side(
            child: switch (_step) {
              _Step.start => BigButton('Connect', onTap: _search),
              _Step.searching => const BigButton('Looking', onTap: null),
              _Step.mine => BigButton('Yes, that is mine', onTap: _pair),
              _Step.pairing => const BigButton('One moment', onTap: null),
              _Step.done => BigButton('Open today', onTap: widget.onDone),
              _Step.trouble => BigButton('Look again', onTap: _search),
            },
          ),
          Side(
            top: 14,
            bottom: 24,
            child: Text('Research device. Not for diagnosis or treatment.', textAlign: TextAlign.center, style: Type.note),
          ),
        ],
      ),
    );
  }
}
