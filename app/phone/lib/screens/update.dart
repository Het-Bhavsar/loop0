import 'dart:async';

import 'package:flutter/material.dart';

import '../model/app_model.dart';
import '../model/update_model.dart';
import '../theme.dart';
import '../widgets.dart';

/// New software for the band, sent from the phone.
class UpdateScreen extends StatefulWidget {
  const UpdateScreen({super.key});
  @override
  State<UpdateScreen> createState() => _UpdateScreenState();
}

class _UpdateScreenState extends State<UpdateScreen> {
  @override
  void initState() {
    super.initState();
    unawaited(Future.microtask(AppScope.read(context).update.look));
  }

  @override
  Widget build(BuildContext context) {
    final m = AppScope.of(context), u = m.update, f = u.file, runs = u.runs?.version, blocked = u.blocked;
    final now = runs == null ? '' : 'Your band runs version $runs. ';
    final (sub, text) = switch (u.step) {
      UpdateStep.sending when !u.canStop => ('Getting ready to restart', 'Keep the app open and the band near your phone.'),
      UpdateStep.sending => (
        'Sending version ${f?.version}',
        'This takes a few minutes. Keep the app open and the band near your phone. The band goes on measuring.',
      ),
      UpdateStep.restarting => ('The band is restarting', 'Its lights stay off for up to a minute while it changes its software. Keep it near your phone.'),
      UpdateStep.checking => ('Checking the new version', 'The band runs it on trial for half a minute, then keeps it. Keep it near your phone.'),
      UpdateStep.done || UpdateStep.back || UpdateStep.problem => (u.title, u.text),
      UpdateStep.idle => switch (u.offer) {
        UpdateOffer.noFile => ('No update in this app', 'New software for the band comes with a new version of this app.'),
        UpdateOffer.badFile => ("The update can't be used", 'The file in this app is damaged or is not made for the band. Nothing was sent.'),
        UpdateOffer.noService => ("This band can't be updated here", 'Its software has no way to take a new one over Bluetooth.'),
        UpdateOffer.current => ('Your band is up to date', '${now}This app brings version ${f?.version}.'),
        UpdateOffer.trial => (
          'Version ${f?.version} is on trial',
          'The band runs it but has not kept it yet. That takes about half a minute near your phone. If the band does not keep it, it goes back to the old version at its next start.',
        ),
        UpdateOffer.ready => (
          'Version ${f?.version} is ready',
          '${now}The update takes a few minutes and the band restarts once. Your minutes on the band stay. If the new version does not run well, the band goes back to the old one.',
        ),
        UpdateOffer.unknown when u.looking => ('Asking the band', 'One moment.'),
        UpdateOffer.unknown when m.link != LinkState.connected => ('The band is out of reach', 'Hold it near your phone to see whether there is an update.'),
        UpdateOffer.unknown => ("The band didn't answer", 'Hold it near your phone and ask again.'),
      },
    };
    final ready = u.step == UpdateStep.idle && u.offer == UpdateOffer.ready;
    final again = u.step == UpdateStep.idle && !u.looking && (u.offer == UpdateOffer.unknown || u.offer == UpdateOffer.trial) && m.link == LinkState.connected;
    return Scaffold(
      body: PageBody(
        children: [
          Header(title: 'Update', sub: sub, close: true),
          if (u.step == UpdateStep.sending)
            Side(
              top: 34,
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.stretch,
                children: [
                  Semantics(label: '${u.percent} per cent sent', excludeSemantics: true, child: OneLine('${u.percent}%', Type.huge)),
                  const SizedBox(height: 22),
                  FourBar(u.percent),
                ],
              ),
            ),
          Side(top: 30, child: Text(text, style: Type.body(17, 25))),
          if (ready && blocked != null) Side(top: 18, child: Notice(blocked)),
          const Spacer(),
          if (u.step == UpdateStep.sending)
            Side(
              top: 24,
              bottom: 24,
              child: BigButton('Stop', kind: ButtonKind.second, onTap: u.canStop ? u.stop : null),
            )
          else if (ready)
            Side(top: 24, bottom: 24, child: BigButton('Update the band', onTap: blocked == null ? u.start : null))
          else if (again)
            Side(top: 24, bottom: 24, child: BigButton('Ask again', onTap: u.look))
          else if (!u.running && u.step != UpdateStep.idle)
            Side(top: 24, bottom: 24, child: BigButton('OK', onTap: u.read))
          else
            const SizedBox(height: 24),
        ],
      ),
    );
  }
}
