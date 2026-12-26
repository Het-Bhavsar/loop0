# Does the light really go through the skin?
**Simulated, 26 Dec 2026. Nothing measured on our own window yet.** Photons are followed one by one from the LEDs through window, skin and black wall to the photodiodes, in the sizes of the E8 case.

| Question | Answer |
|---|---|
| Can light go from an LED straight to a photodiode? | Not with the band touching the skin: 0 of 458,642 green photons. That is under 0.006 % of the light on light skin and under 0.21 % on dark skin |
| Is the black wall needed? | Yes. Without it 4.8 % of the green skips the skin |
| Must the wall be exact? | No. 0.1 mm too short changes nothing |
| Are the photodiodes in the right place? | Yes, 3.4 and 6.1 mm from the lights. At 2.9 mm the green signal is 20 % better, but only 0.05 mm is left beside the wall |
| Would a deeper wall help? | Hardly: 21 % instead of 26 % of the green skips light skin at 0.3 mm |
| What goes wrong? | **A loose band.** Light glints off the skin's surface |

![What a loose band does](images/light/loose-band.png)

| Air under the window | Green that skips the skin, light / dark skin | Green pulse, light / dark skin | SpO2 shown for a true 80 % (light to dark skin) |
|---|---|---|---|
| None | 0 / 0 % | 1.0 / 1.00 | 81 to 82 |
| 0.1 mm | 8 / 66 % | 1.0 / 0.26 | 83 to 87 |
| 0.3 mm | 26 / 87 % | 0.5 / 0.05 | 87 to 95 |
| 1 mm | 16 / 73 % | 0.3 / 0.05 | 90 to 96 |

**So:** **a loose band shows too much oxygen, most of all on dark skin, and the band cannot tell.** The pulse gets fainter too, most of all on dark skin. The rate was still read right on a still arm, with little electrical noise. Comparing the near and the far photodiodes does not show it reliably: that was tried. The app asks for a snug band and says that a loose one reads too high.

**Keep the window polished.** If half of the light that meets a matt window were scattered, 18 % of the green would skip the skin even with a snug band.

## Real tests, in this order
Write down every number. Use the raw light (`raw_sync()` or the app's raw export) and the same LED current throughout.

**Now, on the ADPD4100 evaluation board.** Its window is not ours, so only the direction counts.
1. Pulse on red and infrared as well as green, arm still. Each must show clear beats.
2. The board pressed on lightly, then lifted by a 0.3 mm ring of card that does not cover the light. The pulse should get clearly smaller compared with the steady light.
3. SpO2 beside a finger oximeter, at rest. **Never hold your breath or lower your oxygen for a test.** Low values belong in a qualified lab.

**On the first band, before it is worn: from a bench supply, nobody touching the electrodes.**

| Test | Pass |
|---|---|
| 1. Dark room, LEDs off | Steady light near zero |
| 2. Dark room, LEDs on, window facing a black box, nothing within 10 cm | Under 1 % of the light on light skin (simulated: under 0.1 %). More means light leaks inside the band: look at the wall, its glue and the window |
| 3. The same, with black tape over the window's middle, then over its sides | No change. A change shows where it leaks |
| 4. White paper on the window, then lifted by 0.1 and 0.3 mm of card | The light changes with the gap. Keep the numbers: they are the reference for the next bands |
| 5. A lamp and then sunlight beside the window, LEDs off | The reading stays steady. This is not simulated |

**On the wrist, only after a qualified person has approved the electrode circuit.**

| Test | Pass |
|---|---|
| 6. Snug, then one notch looser, then loose, arm still, 2 minutes each | Pulse rate within 2 bpm of a chest strap when snug. Note the pulse size each time |
| 7. SpO2 beside a finger oximeter, at rest, ten readings, on several people with different skin | Note the difference. No pass mark: this shows how far the estimate is off |

## How far to trust the simulation
- The program agrees with the exact solution for light coming back from skin-like material to 0.0002, and with Fresnel's law.
- Skin data: [blood](https://omlc.org/spectra/hemoglobin/summary.html) and [skin](https://omlc.org/news/jan98/skinoptics.html), Oregon Medical Laser Center. Part data from the makers' datasheets ([SFH 2703](https://look.ams-osram.com/m/d0c25181099b1e/original/SFH-2703.pdf): chip 2.8 x 1.4 mm, p. 4).
- Assumed: smooth, flat skin in even layers, no hair or sweat, resting blood 70 % full of oxygen, light at exactly 525, 655 and 940 nm, a clear and polished window. Real skin differs, so the numbers show direction and size, not the reading you will get.
