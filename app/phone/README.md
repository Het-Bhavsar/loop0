# LOOPØ phone app
Flutter, one code base for iPhone and Android. No account, no server, no analytics: what the band sends stays on the phone until you share it.

```bash
flutter pub get
flutter run
```

No band yet? On the first screen, tap "Look around with a made-up one". The app then runs on made-up data and says so.

## Where things are
| | |
|---|---|
| `lib/model/ble_radio.dart` | Bluetooth. The only file that knows about the radio |
| `lib/model/app_model.dart` | Connection, download, alarm, live pulse, ECG |
| `lib/model/store.dart` | Files on the phone: minutes, ECGs, settings |
| `lib/model/history.dart` | Days, nights and scores from the stored minutes |
| `lib/model/exports.dart` | CSV, and the ECG page (PDF, 25 mm/s, 10 mm/mV) |
| `lib/screens/` | One file per screen |
| `../../sdk/dart` | Protocol and score formulas, usable without the app |

## Tests
```bash
make -C ../../firmware/tests sim
flutter test
```
They talk to the real firmware core, walk through every screen, and check five phone sizes and large text. `LOOP0_PICTURES=folder flutter test` saves every screen as a picture.

Not tested: Bluetooth with a real band. No band has been built.
