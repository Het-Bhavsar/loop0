# Sleep stages and heart rhythm
**Both learned from recordings of other devices. Neither has met a LOOPØ recording.** Every number here comes from people or recordings the model had not seen.

## Sleep stages: in the app, as an estimate
From the minute log: average pulse, the movement flag and the asleep flag. Awake minutes are the ones the band already counts as awake; the others become light, deep or REM. The sleep score does not use the stages. The same rules in all three kits: `sdk/python/loop0/stages.py`, `sdk/js/stages.js`, `sdk/dart/lib/src/stages.dart`.

Test: 28 of 31 people with an Apple Watch and a sleep lab, 11,684 minutes. Three were left out, more than half of their motion is missing.

| | Found | Right when it says so | Minutes a night off |
|---|---|---|---|
| Awake | 29 % | 27 % | 20 |
| Light | 72 % | 71 % | 36 |
| Deep | 58 % | 54 % | 23 |
| REM | 57 % | 62 % | 28 |

All together 63 % of the minutes (kappa 0.39), from 52 to 82 % per person. **Calling every minute light gives 57 %**, so this is a small gain. The balance between the stages was chosen on the same people, so expect slightly less on new ones.

### The whole path
Motion and pulse, the band's own motion, sleep and minute code, the log, the protocol, the kit, the Sleep screen:
- **Real nights.** The motion and pulse of the same 28 people, played into the simulated band: 65 % of 10,410 minutes match the lab, all light would be 56 %, kappa 0.42. Every person judged by a model that never saw them. These are the minutes of the night that the band found, not the same set as in the table, so 65 is not an improvement on 63.
- **A made-up night.** Python, JavaScript and Dart download it from the simulated band and give the same stage for every minute; the app finds the early deep sleep, the late REM and the time up.
- **Found on the way:** the firmware logged the pulse of the last second of each minute, while the stages learned from the average of the minute. It now logs the average.

Still missing: a night on a real LOOPØ. The simulated band gets the pulse as a number; how well the light sensor reads it in a sleeping person is not part of this test.

## Heart rhythm: Python kit only, research only
`from loop0.rhythm import sort_rhythm`, then `sort_rhythm(microvolts)`. It takes out the mains hum, finds the beats and says regular, possible AFib, other or noisy. **Not a diagnosis.** It is not in the app: a result for users is normally a medical device function and needs approval.

Test: 8,528 recordings of 9 to 61 s from a two-finger ECG device, labelled by hand (PhysioNet Challenge 2017), in five parts.

| Label by hand | Said regular | Possible AFib | Other | Noisy |
|---|---|---|---|---|
| Regular, 5,076 | 4,547 | 24 | 449 | 56 |
| AFib, 758 | 18 | **625** | 94 | 21 |
| Other, 2,415 | 569 | 101 | 1,694 | 51 |
| Noisy, 279 | 35 | 9 | 23 | 212 |

- It finds 82 of 100 AFib recordings and misses 18.
- **False alarms:** 134 of the 759 recordings it calls possible AFib are something else. In everyday people AFib is much rarer than here, so there most alarms would be false.
- The same person may be in both the learning and the test part; the data does not say. That can make the numbers look better.
- With 50 Hz hum added to 700 recordings, the score for AFib fell from 0.85 to 0.53. With our hum filter it came back to 0.79.

## Where the data comes from
Walch and others, PhysioNet sleep-accel 1.0.0, doi 10.13026/hmhs-py35. Clifford and others, PhysioNet Challenge 2017 1.0.0, doi 10.13026/d3hm-sf11. Both ODC-By 1.0: anyone may use them, also in products, when the source is named. The recordings are not in this repository. The training code is not in this repository either; open an issue if you want it.

## Next
Record LOOPØ nights beside a sleep lab or a good reference, and LOOPØ ECGs that a cardiologist has labelled. Then train again and test on people who were not in the training.
