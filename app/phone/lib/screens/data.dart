import 'dart:io' show FileSystemException;

import 'package:flutter/material.dart';
import 'package:flutter/services.dart' show PlatformException;
import 'package:loop0/loop0.dart' show BandError;

import '../model/app_model.dart';
import '../model/exports.dart';
import '../model/history.dart';
import '../theme.dart';
import '../widgets.dart';
import 'ecg.dart' show RecordingsScreen;
import 'today.dart' show open;

class DataScreen extends StatefulWidget {
  const DataScreen({super.key});
  @override
  State<DataScreen> createState() => _DataScreenState();
}

class _DataScreenState extends State<DataScreen> {
  String? _busy, _said;

  Future<void> _do(String what, Future<String?> Function() job) async {
    if (_busy != null) return;
    setState(() {
      _busy = what;
      _said = null;
    });
    String? said;
    try {
      said = await job();
    } catch (e) {
      said = switch (e is BandError ? e.code : 'LINK_FAILED') {
        'DISCONNECTED' => 'The band is out of reach. Hold it near your phone and try again.',
        'NO_SENSOR' => 'This band keeps no raw signals.',
        _ when e is FileSystemException || e is PlatformException => "That didn't work. Look whether the phone has room left, then try again.",
        'BUSY' => 'The band is busy. Try again in a minute.',
        _ => "The band didn't answer. Try again.",
      };
    }
    if (mounted) {
      setState(() {
        _busy = null;
        _said = said;
      });
    }
  }

  @override
  Widget build(BuildContext context) {
    final m = AppScope.of(context), go = Navigator.of(context);
    Widget row(String text, VoidCallback onTap) => Side(
      child: ListRow(
        text: text,
        height: Gap.row,
        onTap: onTap,
        trailing: _busy == text ? Text('Working', style: Type.body(15, 20, color: Tone.soft)) : ListRow.arrow,
      ),
    );
    const minutes = 'Export every minute', raw = 'Export raw signals, last hour';
    final stamp = clockStamp(m.clock());
    return Scaffold(
      body: PageBody(
        children: [
          const Header(title: 'Your data', sub: 'On this phone and on your band', close: true),
          Side(
            top: 24,
            bottom: 14,
            child: Text('The app has no account and sends nothing anywhere. A file leaves this phone only when you export it here.', style: Type.body(16, 23)),
          ),
          if (_said != null) Side(bottom: 10, child: Notice(_said!)),
          row(
            minutes,
            () => _do(minutes, () async {
              final all = await m.store.allMinutes();
              if (all.isEmpty) return 'There are no minutes to export yet.';
              await shareFiles({'LOOP0-minutes-$stamp.csv': utf8Bytes(minutesCsv(all))});
              return null;
            }),
          ),
          row(
            raw,
            () => _do(raw, () async {
              final pages = await m.lastHour();
              if (pages.isEmpty) return 'The band has no raw signals from the last hour.';
              await shareFiles({for (final e in rawCsv(pages).entries) 'LOOP0-$stamp-${e.key}': utf8Bytes(e.value)});
              return null;
            }),
          ),
          row('ECG recordings', () => open(context, const RecordingsScreen())),
          const Spacer(),
          Side(
            top: 24,
            child: BigButton(
              'Delete the data on the band',
              kind: ButtonKind.second,
              onTap: () async {
                if (await confirm(
                  context,
                  title: 'Delete the data on the band?',
                  text: 'Its minutes and raw signals go away for good. What this phone already has stays here.',
                  yes: 'Delete on the band',
                )) {
                  await _do('erase', () async {
                    await m.eraseBand();
                    return 'The band is empty.';
                  });
                }
              },
            ),
          ),
          Side(
            top: 10,
            bottom: 24,
            child: BigButton(
              'Delete everything on this phone',
              kind: ButtonKind.second,
              onTap: () async {
                if (!await confirm(
                  context,
                  title: 'Delete everything on this phone?',
                  text: 'All minutes, nights, ECG recordings and settings go away for good, and the band is disconnected.',
                  yes: 'Delete everything',
                )) {
                  return;
                }
                go.popUntil((r) => r.isFirst);
                m.demo ? m.onSwitch?.call(false) : await m.deleteEverything();
              },
            ),
          ),
        ],
      ),
    );
  }
}

String clockStamp(DateTime t) => dayOf(t).toIso8601String().substring(0, 10);
