# From light to pulse, variability and sleep
**Everything here ran on a computer with made-up signals. It builds for the chip, but never ran on one and was never tried on a wrist.**

## What Ambiq publishes
| Package | What it is | Licence | Used here |
|---|---|---|---|
| [nsx-physiokit](https://github.com/AmbiqAI/nsx-physiokit) 0.1.0 | C code: beats in a light signal, intervals, variability, tilt | BSD-3 | **Yes, on the band**, unchanged, in `firmware/third_party` |
| [sleepKIT](https://github.com/AmbiqAI/sleepkit), sleep or awake (SD-2-TCN-SM) | 39 KB trained model, motion only | Code BSD-3. The model's training data is [non-commercial](https://ambiqai.github.io/sleepkit/datasets/cmidss/), and Ambiq says old models need a [review of their rights](https://ambiqai.github.io/sleepkit/model-licensing-policy/) | **Optional, on a computer** (`sdk/python/loop0/ambiq_sleep.py`). The file is not shipped: download it from Ambiq |
| sleepKIT, sleep stages | Models with 14 inputs, among them blood oxygen | same | **No.** Our blood oxygen is a spot estimate without calibration, not a night of it, and Ambiq's own page gives 75.5 % for four stages. Ours: [sleep-and-rhythm.md](sleep-and-rhythm.md) |
| [heartKIT](https://github.com/AmbiqAI/heartkit) | Trained models for ECG: rhythm, beat types | BSD-3 code | **No.** The app does not judge heart rhythm. The Python kit has a small tool of our own, for research only |

Ambiq says itself that nsx-physiokit was only compiled, never run on a board, and is not declared for Zephyr ([its compatibility page](https://github.com/AmbiqAI/nsx-physiokit/blob/main/docs/compatibility.md)). Reading it, we found four faults and work around them: `firmware/third_party/nsx-physiokit/README.md`.

## How it works on the band
| Step | How |
|---|---|
| Light | 25 readings a second. WHOOP 5.0: [26 by its maker](https://www.businesswire.com/news/home/20250508546933/en/WHOOP-Unveils-WHOOP-5.0-and-WHOOP-MG-Powerful-New-Devices-with-Breakthrough-Health-and-Longevity-Features), [25 measured](https://github.com/LeonardSEO/wearable5.0/blob/HEAD/FINDINGS.md) |
| Motion | **100 readings a second**, averaged by four, so knocks do not turn up as slow movement. WHOOP 5.0 [sends 100 a second](https://github.com/ryanbr/noop/pull/1709) when asked |
| Motion chip | TDK ICM-45686 in ours. WHOOP 5.0 has a TDK six-axis chip ([TechInsights](https://electronics360.globalspec.com/article/23159/techinsights-teardown-whoop-5-0)); that it is also the ICM-45686 comes from [reverse engineering](https://github.com/chukfinley/whoopsi). Our gyroscope is off, to save power |
| Motion noise | An adaptive filter (NLMS, three axes) takes out the part of the light that follows the wrist. This is our code, not Ambiq's, and we do not know WHOOP's method |
| Pulse | Our own method on the whole wave, after the motion filter |
| Variability | Ambiq's beat finder and formulas, once a minute: RMSSD, SDNN, pNN50. Beats found at the wrong moment are left out by our own filter, and so is a real beat that comes early: the numbers are about the normal beats. No number while moving, above 150 bpm, or when it disagrees with our own pulse by more than 5 % |
| Asleep | A published rule ([van Hees and others, 2015](https://doi.org/10.1371/journal.pone.0142533)): the arm's angle has not turned by more than 5 degrees for 5 minutes, and there is a pulse. Tilt from Ambiq's code |
| The night | `night()` in both SDKs: time asleep, middle RMSSD, lowest resting pulse |

## What the tests show
| Test, made-up signals | Result |
|---|---|
| RMSSD, true 25 to 117 ms, 40 to 140 bpm | within 7 % |
| Pulse with a swinging arm, 30 cases, motion noise much larger than the pulse | wrong by 1.6 bpm on average, 45.8 without the filter. Worst case 19.6 |
| Arm swinging at exactly the pulse rate | **wrong by 19.5 bpm.** No motion filter can tell the two apart |
| Same tests with Arm's own library instead of our stand-in | the same numbers |
| Ambiq's sleep model: our inputs and answers against Ambiq's own code | the same, to the last digit |

## Not proven
- **Real wrists.** Real motion noise is not a clean copy of the movement. Expect much worse than 1.6 bpm until it is tried with a chest strap beside it.
- **Lying still but awake counts as sleep.** So does any still arm with a pulse.
- **Ambiq's sleep model** scored [92.2 %](https://ambiqai.github.io/sleepkit/detection-comparison/) when Ambiq checked the file again, not the [95.9 %](https://ambiqai.github.io/sleepkit/zoo/detect/) on its page, and it found 83 % of the sleep. On our made-up nights it said "awake" throughout.
- **Battery.** 100 motion readings a second wake the chip 100 times a second instead of 25. Not measured.
- **A run on the chip.** The build works (Zephyr 4.5.1, SDK 1.0.1: 168 KB of flash, 136 KB of RAM), and the health tests pass on Arm's own library on a PC (`make dsp`, 148,547 checks). No board has run it.
