# Blood oxygen (SpO2)
**An estimate, not calibrated. Tried only on made-up signals, never on a wrist.** Do not use it to decide about health.

**How it works.** For 35 s the ADPD4100 lights green, red and infrared one after the other, 25 times a second. The first 5 s set the light level. Then red and infrared are each compared with the green pulse in six parts of 5 s. That gives the ratio R, and the number is 110 - 25 R.

**Why it can be wrong.** 110 - 25 R is the textbook line for a clip that shines through a finger. Ours looks at light that comes back from a wrist. The LEDs are ordinary indicator parts (red CT-1608UR660C, infrared XL-1608IRC940), and their exact colour matters: a few nm shift the result.

**A loose band reads too high.** In simulation, 0.3 mm of air under the window shows a true 80 % as 87 on light skin and 95 on dark skin, and the band cannot tell. Wear it snugly: [light-path.md](light-path.md).

**When it gives no number**
| Case | Answer |
|---|---|
| Arm moves in more than 2 of the 6 parts | "Your arm moved" |
| Pulse faint or uneven, parts disagree by more than 4 %, result under 70 or over 104 | "The signal isn't clear" |
| On the charger, or during an ECG | Refused |

**Checked on a computer**
| Test | Result |
|---|---|
| 160 readings, 72 to 100 %, 45 to 150 bpm | worst error 1.3 |
| 200 with a faint pulse | 183 refused, the others within 2.4 |
| 900 with shaking that the motion sensor misses, which would read as about 85 % | 700 refused, none falsely low |
| Which LED lights in which time slot, against the boards | right |

**For research.** The band keeps the raw red and infrared light of every reading. Python: `await band.spo2()` and `raw_sync()` (`red_ir`). App: raw export, `red_infrared.csv`.

**What is needed for a real number**
1. LEDs with a specified wavelength, made for this use.
2. A comparison with a reference oximeter on real people, over a range of oxygen levels and skin tones, run by a qualified lab. Then our own line replaces 110 - 25 R.
3. Before that, a first look: the ADPD4100 evaluation board with red and infrared, beside a finger oximeter.

**Not there:** readings during sleep.
