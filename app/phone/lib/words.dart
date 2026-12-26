import 'model/app_model.dart';
import 'model/history.dart';
import 'model/radio.dart';

const _days = ['Monday', 'Tuesday', 'Wednesday', 'Thursday', 'Friday', 'Saturday', 'Sunday'];
const _months = ['January', 'February', 'March', 'April', 'May', 'June', 'July', 'August', 'September', 'October', 'November', 'December'];

String longDate(DateTime d) => '${_days[d.weekday - 1]} ${d.day} ${_months[d.month - 1]}';
String shortDay(DateTime d) => _days[d.weekday - 1].substring(0, 3);
String _two(int n) => n.toString().padLeft(2, '0');
String clockTime(DateTime d) => '${_two(d.hour)}:${_two(d.minute)}';
String clockMinutes(int m) => '${_two(m ~/ 60)}:${_two(m % 60)}';

/// 432 → 7 h 12 min
String hours(int minutes) => minutes < 60 ? '$minutes min' : '${minutes ~/ 60} h ${minutes % 60} min';

/// An estimate, to the nearest ten minutes: 97 → 1 h 40 min
String about(int minutes) => hours((minutes / 10).round() * 10).replaceFirst(' h 0 min', ' h');

/// 4210 → 4,210
String thousands(int n) => '$n'.replaceAllMapped(RegExp(r'\B(?=(\d{3})+$)'), (_) => ',');

String stepsLeft(int steps, int goal) =>
    steps >= goal ? 'You reached your goal of ${thousands(goal)}' : '${thousands(goal - steps)} to go to your goal of ${thousands(goal)}';

/// 432 → 7:12
String hoursShort(int minutes) => '${minutes ~/ 60}:${_two(minutes % 60)}';

String ago(DateTime? t, DateTime now) {
  if (t == null) return 'Not synced yet';
  final m = now.difference(t).inMinutes;
  if (m < 1) return 'Last synced just now';
  if (m == 1) return 'Last synced a minute ago';
  if (m < 60) return 'Last synced $m minutes ago';
  if (dayOf(t) == dayOf(now)) return 'Last synced at ${clockTime(t)}';
  if (dayOf(t) == addDays(dayOf(now), -1)) return 'Last synced yesterday at ${clockTime(t)}';
  return 'Last synced ${t.day} ${_months[t.month - 1]}, ${clockTime(t)}';
}

String signed(num v, [int digits = 0]) {
  final s = v.abs().toStringAsFixed(digits);
  return double.parse(s) == 0 ? s : '${v < 0 ? '\u2212' : '+'}$s';
}

/// The one sentence under the Ready score. It says only what the score's own parts say.
String todaySentence(DayView d, {required bool hasBand, bool downloading = false}) {
  if (d.readyScore case final r?) {
    final n = d.night!.night, share = n.asleep / d.goals.need, heart = r.variability + r.restingHeart;
    final slept = share >= 1
        ? 'You slept as long as you need'
        : share >= 0.9
        ? 'You slept close to what you need'
        : share >= 0.75
        ? 'You slept less than you need'
        : 'You slept much less than you need';
    final settled = heart > 4
        ? 'your heart settled better than on most nights'
        : (heart < -4 ? 'your heart settled less than on most nights' : 'your heart settled about as usual');
    return '$slept, ${(share >= 0.9) == (heart >= -4) ? 'and' : 'but'} $settled.';
  }
  if (!hasBand) return 'Connect your band to see how you slept and how hard your day was.';
  if (downloading && (d.night == null || d.nightsKnown < 7)) {
    return 'Your days are on their way from the band. The first time takes a few minutes; keep it near the phone.';
  }
  if (d.night == null) return "There is no sleep from last night. Wear the band to bed and it shows up here after the next sync.";
  if (d.nightsKnown < 7) return 'Ready compares last night with your own nights, so it needs seven of them first.';
  return "The band didn't get a clear enough signal last night for a score.";
}

String bandLights(int percent) => switch (percent) {
  > 75 => 'Four lights: 75 to 100%',
  > 50 => 'Three lights: 50 to 75%',
  > 25 => 'Two lights: 25 to 50%',
  _ => 'One light: under 25%',
};

/// Minutes that are not in the app and never will be. Null when there are none.
String? lossWords(int undated, int lost) {
  if (undated + lost == 0) return null;
  String minutes(int n) => n == 1 ? '1 minute' : '$n minutes';
  return [
    if (undated > 0) "${minutes(undated)} can't be shown: the band had restarted and didn't know the time, so nobody can say when they were.",
    if (lost > 0)
      '${minutes(lost)} did not reach the app: they got lost on the way, or the band had no room left and wrote over them. They are missing from your days.',
  ].join(' ');
}

const String forgetText =
    'Put the band on its charger, then double-tap it four times within 10 seconds. Its lights flash and it buzzes. After that it pairs with the next phone. '
    'Do this for a new phone, or after you removed LOOP\u00D8 in the Bluetooth settings of this one. Your minutes on the band stay.';

/// What to do when Bluetooth is not there.
(String, String) radioProblem(RadioState s) => switch (s) {
  RadioState.off => ('Turn on Bluetooth', 'The phone and the band talk over Bluetooth. Turn it on in the settings of your phone, then try again.'),
  RadioState.denied => ('LOOP\u00D8 may not use Bluetooth', 'Allow Bluetooth for LOOP\u00D8 in the settings of your phone, then try again.'),
  _ => ('No Bluetooth here', 'This phone has no Bluetooth that works with the band.'),
};

String linkWords(AppModel m) => switch (m.link) {
  LinkState.connected => ago(m.syncedAt, m.clock()),
  LinkState.connecting => 'Connecting',
  LinkState.waiting when m.radioState != RadioState.ready => radioProblem(m.radioState).$1,
  LinkState.waiting => 'Out of reach. ${ago(m.syncedAt, m.clock())}',
  LinkState.none => m.hasBand ? 'Not connected' : 'No band yet',
};
