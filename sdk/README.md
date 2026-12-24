# SDK

| Folder | |
|---|---|
| `python/` | `loop0`: connect, live data, log and raw download, scores, `night()`. Bluetooth needs `pip install bleak` |
| `js/` | The same for JavaScript, with a Web Bluetooth transport |

The three scores (Ready, Effort, Sleep, 0 to 100) are plain formulas in `scores.py` and `scores.js`. Effort uses Edwards' heart-rate zones. The other weights are my own choice,
and none has been tested against a health outcome.

Tests run against the firmware core on a PC, not over real Bluetooth yet: build `firmware/tests` first, then `python3 test_sdk.py` and `node test.js`.
`ambiq_sleep.py` can run Ambiq's sleep model. The model is not included, and its training data is non-commercial.
