# What has been tested, and how

Everything here ran on a computer, with made-up signals and models of the chips written from their datasheets. **No LOOPØ board exists yet.**
The only measurement so far is the [bench test](../README.md#bench-tests) of the light sensor.

## The whole band, from pairing to an update

`firmware/tests/whole_band.c` runs every file of the band's firmware, unchanged, on made-up chips, a made-up radio and a made-up wearer.
`journey.py` lives through 13 stories with it. The phone app has five more of its own, on the same band.

| Story | What came out |
|---|---|
| Pairing | One phone, encrypted. Four double taps on the charger free the band for another phone |
| Pulse | 45 to 170 bpm, the worst single reading off by 2.0 |
| Heart-rate variability | True 28, 57 and 113 ms, read 28 to 29, 55 to 57 and 103 to 109 |
| Moving arm | At most one reading in ten wrong while the arm shakes, right again at rest |
| ECG | 30 seconds without a gap, 35 beats, refused on the charger |
| Blood oxygen | Refused when moving or not worn. An estimate, not calibrated. A loose band reads too high ([light path](light-path.md)) |
| Light | With a snug band no light reaches the photodiodes without going through skin, in 458,642 simulated photons. [Results and the real tests still to do](light-path.md) |
| One night | 452 of 454 minutes of sleep found, 72 to 78 % of the sleep stages as made |
| Raw light and motion | 44,675 and 44,760 samples in half an hour, none missing |
| Double tap | One tap does nothing. Two show the battery or stop the alarm |
| On a table | The light rests, and comes back with the first movement |
| Weak radio link | Everything arrives in the end, also after the link is lost |
| Firmware hangs | Lights off after 1 second, restart after 4. Pairing and stored minutes stay |
| Charging | 10 mA while the pack looks for metal, then 50 mA |
| Update over Bluetooth, from the app | Goes on after a lost link, is tried, kept, and thrown out by itself if it hangs |

## The parts

| Part | Test | Result |
|---|---|---|
| Firmware core | 132,578 checks, 400,000 random messages | pass |
| Light sensor driver | 944,355 checks against a model of the chip, with a fault at every step | pass |
| Memory driver and raw log | 381,220 checks, 400 power cuts | nothing stored was lost |
| Pulse, variability, motion cancelling, sleep | 148,535 checks | pass |
| Double tap, charging, radio, update rules | 404 bus faults, 37, 905 and 3,701 checks | pass |
| Update | MCUboot's own code, the power cut at every step, 2,057 times | the band always starts |
| Charger pack | 839 checks with the simulated coils | pass |
| GreenPAK | 252 places where a wrong bit matters, 1,094 checks of the programmer | every wrong bit is noticed |
| Python, JavaScript, Dart | The same nights and ECGs through all three | same numbers |
| Phone app | Every screen at several sizes, faults, lost links | pass |
| Boards | Every connection, gap and hole read back from the Gerbers, and held against the makers' limits | pass |
| Case | Every part against every other in the CAD model | fits |

## Physics

| | Tool | Result |
|---|---|---|
| Supplies, ECG input, all loads at once | ngspice | 6 of 7 pass. **50 Hz hum fails**: about a quarter of a beat. The app takes a steady hum out afterwards |
| Antenna on a wrist | two field solvers, one is openEMS | about a quarter of the power gets out, 15 % when soaked. [More](numbers.md) |
| Wireless charging | ngspice and coil calculation | 36 % from cell to band, a fill in about 2.8 hours |
| Heat on the skin | 3D heat model | 40.7 °C in a 25 °C room, 42.8 °C at 35 °C |
| Static electricity | ngspice, 8 kV touch and 15 kV air | the skin contacts pass with 69 of 100 V at worst. **Two places fail**, see [open items](open-items.md) |
| Radio noise | calculation, right to about ±15 dB | the band passes with 29 dB to spare. The charger with its USB cable in is not proven |

## Run it yourself

[build-and-test.md](build-and-test.md). The software tests also run on GitHub with every change.

## What only a real band can tell

Skin, real light, real movement, radio through the air, how hard a tap must be, heat, water, static, and whether any number is right on a person.
