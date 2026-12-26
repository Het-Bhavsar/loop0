# SDK

| Folder | |
|---|---|
| `python/` | `loop0`: connect, live data, log and raw download, scores, sleep stages, blood oxygen, ECG hum filter, `night()`. Bluetooth needs `pip install bleak` |
| `js/` | The same for JavaScript, with a Web Bluetooth transport |
| `dart/` | The same for Dart and Flutter. The phone app uses it. You bring the Bluetooth library |

The three scores (Ready, Effort, Sleep, 0 to 100) are plain formulas in `scores.py`, `scores.js` and `scores.dart`. Effort uses Edwards' heart-rate zones. The other weights are my own choice,
and none has been tested against a health outcome.

Tests run against the firmware core on a PC, not over real Bluetooth yet: build `firmware/tests` first, then `python3 test_sdk.py` and `node test.js`, `dart test`.
`rhythm.py` (Python only) sorts ECG recordings by rhythm. **For research only, not a diagnosis:** it misses 18 of 100 AFib recordings and gives false alarms ([numbers](../docs/sleep-and-rhythm.md)).
`ambiq_sleep.py` can run Ambiq's sleep model. The model is not included, and its training data is non-commercial.
