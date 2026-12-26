# Charging at 13.56 MHz
**Drawn, checked and simulated. Nothing built, nothing measured.**

The pack slides on from the strap side and sends power through the top of the pod, without contacts. Boards: [charger-board](../hardware/charger-board), [charging-coil](../hardware/charging-coil) and [sensor-board](../hardware/sensor-board).

## How good it is, beside two other ways
Charging at 70 mA, pack not on USB. Same method for all three, good to about 2 C.
| | Printed coil, Qi | Wire coil, Qi | **13.56 MHz, as drawn here** |
|---|---|---|---|
| Energy from the pack's cell that reaches the band | 27 % | 47 % | **40 %** |
| One pack fills the band | 0.5 times | 0.9 | **0.96** (450 mAh in the pack, the others 400) |
| Heat made in the band | 151 mW | 151 mW | **250 mW** |
| Hottest skin, air 25 / 35 C | 39.8 / 42.0 | 37.9 / 40.1 | **41.0 / 43.1** |

- **It is the warmest of the three on the skin.** I chose it because it is what WHOOP uses.
- The radio filter costs about 8 points in the link. It has to stay: without it the harmonics have only 1 to 2 dB to spare.
- **The firmware charges at 50 mA:** skin 40.7 / 42.8 C, 0.85 fills of the 120 mAh cell from one pack. From 41 C the band takes 24 mA: 38.7 / 40.7 C. With the pack on USB at the same time 41.4 / 43.5 C, so do not wear it then.
- An earlier version of this page said about 1 C less. The heat model had one chip in the wrong place.
- What the Qi transmitter chip itself draws is not in the figures, so both Qi columns are a little too good.

## What is on the boards
- **Pack cell:** 450 mAh, charged from USB with 0.18 A. The cell allows 0.225.
- **Pack:** booster 5.28 V, ST25R3916B with a 27.12 MHz crystal, filter (L2, L3 100 nH, C32, C33 150 pF across them, C34, C35 220 pF), C11 and C13 560 pF, coil 14 x 22 mm, 4 turns, on the band side.
- **Band:** coil 10.8 x 19.9 mm, 3 turns; C51 430 pF; four PMEG2005ELD; 5 V regulator NCP730BMT500TBG; then the BQ21061 as before.
- The regulator is needed: without load the voltage climbs to about 7.5 V (7.8 V at worst in the cases run), and the BQ21061 shuts its input above 5.5 V.
- It keeps working with 1 mm more gap, 0.5 mm less, and 5 % off in the tuning capacitors.

## How the pack knows what it is doing
There is no message back from the band. The pack measures its own current and the voltage on its coil.
- **Power:** four drive levels, chosen by the current.
- **Metal:** a check at the lowest drive in the first two seconds. Finds about 0.2 to 0.4 W of heating, not less. Metal that slips in later is caught only by the overload limit.
- **Full:** current near its starting level for 5 minutes.
- The limits are simulated. They must be measured on the first pack and band.

## Radio rules
Estimated for the coil alone. The 13.56 MHz field is far below the limits. The harmonics had only 1 to 2 dB to spare without the filter; the filter lowers them by about 8 dB or more. A USB cable can add more than the coil does and is not in the estimate. **India's rules are not checked. A lab must measure it.**

## The first seconds
The band keeps quiet for 3.5 s on the pack: no motor, no lights, no flash writing, and 10 mA of charging, so the pack does not take it for metal. Then:

| Skin side | Charging |
|---|---|
| Below 41 °C | 50 mA, about 2.8 hours for the 120 mAh cell |
| From 41 °C, until it is back at 39 °C | 24 mA |
| From 43 °C, or no temperature reading | 10 mA. The pack takes that for a full band and stops after 5 minutes |
| Above 45 °C at the charger chip's own sensor | none, the chip stops by itself |

50 mA is for the cell in [parts.md](parts.md), which takes 60 at most. For another cell set `CONFIG_LOOP0_CHARGE_MA`. If the band hangs, the charger chip falls back to 10 mA by itself, and it always stops after 6 hours.

## Open
1. No temperature sensor at the pack's coil.
2. ST must confirm pins 29 and 31 on ground in I2C mode.
3. The firmware of both sides is tested on a computer and compiles, but has never run on hardware.
4. The electrode circuit on the sensor board needs a qualified person's approval.
5. Losses in the ferrite, contact between pack and band, and the inductor's quality at 13.56 MHz are assumed.

## Chips looked at
Renesas PTX30W (band): obsolete at DigiKey, no stock. ROHM ML7660 with ML7661: made for this, one chip on each side, no stock found; the better choice if ROHM sends samples. ST25R3916B: 2,401 at JLCPCB when looked up.
