# Numbers

All from the CAD model, calculation or simulation. **None measured.**

## Size

| | |
|---|---|
| Pod | 37.6 × 24.8 × 10.1 mm |
| With the metal frame | 43.3 × 25 mm, 11.3 mm to the top of the knit |
| Weight | about 17.6 g and 3.5 g of knit |
| Charger pack | 46.6 × 37.6 × 13.1 mm, 19.5 mm with its skirts |

## Antenna

Own field solver, 0.5 mm grid, a block of muscle-like material as the wrist, lossless metal, part losses included. C18 empty, L6 3.9 nH, C19 0.5 pF. Worst value from 2.40 to 2.48 GHz.

| Case | Power that gets out |
|---|---|
| Worn | −6.1 dB (25 %) |
| Worn, grid half as large | −6.9 dB (20 %) |
| Worst case, no charging coil fitted | −7.7 dB (17 %) |
| Worst case, pads 30 % off in capacitance | −9.4 dB (11 %), limit −10 dB |

The two grids differ by 0.8 dB, so do not trust these to better than about 1.5 dB. The frame was reshaped a little after the simulation.

## Charging

| | |
|---|---|
| Receiver coil | 2 × 12 turns, 0.98 Ω, 8.07 µH |
| Coil to coil | 58 to 64 % |

## Memory

512 MB NAND holds about 23 days of light and motion at 25 records a second plus ECG recordings. The 8 MB NOR holds more than 200 days at one record a minute.

## Tests on a PC, with made-up signals and models of the chips

| Test | Checks |
|---|---|
| Core: pulse, ECG, touch, lights, protocol | 129,367 |
| ADPD4100 driver against a model of the chip | 910,945 |
| NAND driver and raw log, with 400 power cuts and 59 bad blocks | 381,193 |
| Variability, motion filter, sleep | 145,742 |
| Charger pack logic | 67 |

They show that the code does what was meant, not that the band is accurate.

| Signal test | Result |
|---|---|
| Pulse, 40 to 200 bpm, three noise levels | worst error 0.94 bpm |
| Pulse with a swinging arm | 1.6 bpm off on average, 45.8 without the motion filter |
| Arm swinging at exactly the pulse rate | wrong by 19.5 bpm |
| RMSSD, 25 to 117 ms | within 7 % |
