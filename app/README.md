# The app

Flutter, one code base for iPhone and Android, in [`phone/`](phone). No account and no server: what the band sends stays on your phone until you share it.

| iPhone 17 | | | | |
|---|---|---|---|---|
| ![today](screens/iphone/1-today.png) | ![sleep](screens/iphone/2-sleep.png) | ![body](screens/iphone/3-body.png) | ![ecg](screens/iphone/4-ecg.png) | ![band](screens/iphone/5-band.png) |

| Android 14 | | | | |
|---|---|---|---|---|
| ![today](screens/android/1-today.png) | ![sleep](screens/android/2-sleep.png) | ![body](screens/android/3-body.png) | ![ecg](screens/android/4-ecg.png) | ![band](screens/android/5-band.png) |

More screens:

| | | | |
|---|---|---|---|
| ![Today](screens/1-today.png) | ![Ready](screens/2-ready.png) | ![Effort](screens/3-effort.png) | ![Sleep](screens/4-sleep.png) |
| ![Wake-up buzz](screens/4b-alarm.png) | ![Body](screens/5-body.png) | ![Blood oxygen, estimated](screens/5d-oxygen-done.png) | ![ECG, recording](screens/6c-recording.png) |
| ![ECG, saved](screens/6d-saved.png) | ![Band](screens/7-band.png) | ![Your data](screens/7b-data.png) | ![First connection](screens/8-first-connection.png) |

The first ten were taken on a simulated iPhone and an Android emulator, the others by the app's own screen test. All data in them is made up.

- **Today**: recovery (Ready), strain (Effort), heart rate and sleep. Every score shows the sum behind it, from 0 to 100
- **Live pulse**, and last night against your own usual range
- **Sleep stages**, a rough estimate: 63 of 100 minutes match a sleep lab, on recordings from another watch ([how](../docs/sleep-and-rhythm.md))
- **Blood oxygen** on request, as an estimate without calibration ([why](../docs/blood-oxygen.md))
- **ECG**, 30 seconds, upright on either wrist, mains hum taken out. Share it as a page for a doctor (PDF, 25 mm/s) or as numbers
- **Wake-up buzz**, find my band, battery
- **Your data**: every minute and the raw signals as CSV. Delete it all with one button

To run it, with or without a band: [`phone/README.md`](phone/README.md).

It has not talked to a real band over Bluetooth yet, because none is built. It does not judge heart rhythm, on purpose.
The scores have not been tested against health outcomes. Keep the notes that say so.
