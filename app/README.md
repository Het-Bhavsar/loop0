# The app

Eight screens, as a design. **There is no app yet.** The numbers in the pictures are samples.

| | | | |
|---|---|---|---|
| ![Today](screens/1-today.png) | ![Ready](screens/2-ready.png) | ![Effort](screens/3-effort.png) | ![Sleep](screens/4-sleep.png) |
| ![Body](screens/5-body.png) | ![ECG](screens/6-ecg-start.png) | ![Band](screens/7-band.png) | ![First connection](screens/8-first-connection.png) |

## To build it

- Connection, download and scores are in [`../sdk/js`](../sdk/js), the data format in [`../protocol/protocol.json`](../protocol/protocol.json).
- iPhone browsers have no Web Bluetooth, so an iPhone app needs its own small transport with the same open, send and close functions.
- Still missing in the pictures: the wake-up alarm, and the warning when charging does not work (flag `NOT_CHARGING`).
- No sleep stages, no rhythm judgement and no blood oxygen number, on purpose.
- The scores have not been tested against health outcomes. Keep the notes that say so.

Look: ground `#F6F8F8`, text `#12181A`, one green `#0B7A55` for data only. Red Hat Display and Red Hat Text.
