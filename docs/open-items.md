# Open items

No LOOPØ board has been built. The one bench test so far, the ADPD4100 on its evaluation board, is on the [front page](../README.md#bench-tests). These come first.

## Safety, before anyone wears or touches a powered band

1. **The electrode circuit needs approval by a qualified person.** R3 to R9, C10 to C16, ESD1 and ESD2 on the sensor board, D5, L5, C51 and TP9 on the main board, the line ECG_TOP across both boards, and the steel finger pad.
   Keep at least 0.18 mm from electrode tracks to every supply and LED track.
2. **Battery.** The cell is chosen ([LiPol LP402020](https://www.lipobatteries.net/product/3-7v-hot-selling-standard-lipo-batteries-lp402020-120mah-0-444wh/), 120 mAh, 4.0 × 20 × 21 mm, with protection board), but its page shows no safety certificate. Ask the maker for UN 38.3 and IEC 62133 papers. Small shop cells with 300 mAh and more on the label cannot be true for this size.
   Never use a swollen or damaged cell.
3. **Heat while charging.** By simulation the skin gets to 40.7 °C at 25 °C and 42.8 °C in a warm room, close to the 43 °C limit for long contact. The band turns the current down from 41 °C. Measure it before anyone charges the band on the wrist.
4. **Static.** By calculation the skin contacts take a 15 kV spark: 69 V on a resistor rated for 100 V. Two places are still open. A spark that gets in through a seam puts 1.37 A into the radio pin, which allows 1.33: glue every seam.
   A spark onto the USB supply contact of the charger puts 17 to 28 V on a pin of U2 rated for 8 V, for under a nanosecond. Test 8 kV contact and 15 kV air on a real one.
5. **Skin contact.** Steel and nickel release (EN 1811), sweat, sealing: not tested.

## Before ordering boards

1. **Main board, JLCPCB.** 8 layers, 0.8 mm, laser holes. Inside their published limits. Get a written yes to 0.25 mm pads on 0.1 mm laser holes and to the hole spans L1-L3, L5-L8 and L6-L8, and ask for the layer stack: layer 1 to 2 must be 0.07 to 0.10 mm.
2. **Sensor board, PCBWay.** Rigid-flex, which JLCPCB does not make. Their order form stops at 0.10 mm tracks and their table allows 0.075; ours are 0.08. Get a written yes. The files cannot say which part bends: it is the tail, from the board edge to the plug, and only layers 2 and 3 run through it.
   The drill file from layer 1 to layer 2 holds marks at the plug that are not holes. Tell the maker.
3. **Bare lands.** XL1, XG1 to XG3, XS1 to XS7, XS9 and XS10 on the front and 41 pads on the back of the main board stay empty.
4. **Parts.** Every line of the BOMs has its maker and part number. The motor (VG0832013D) and the charger's battery (LP602040) are not sold by LCSC, so they have no order code.
   To measure on the first sensor board: C65, 4.7 µF 16 V, feeds the 5 V regulator U17, which wants at least 1 µF left at 5 V (its datasheet, p.21). A 4.7 µF 0402 of another maker with a published curve keeps 36 % there: 1.7 µF, about 1.15 µF at worst. Murata's curve for this part was not checked.
   **Scarce parts, stock at LCSC/JLCPCB on 26 Dec 2026:** U1 AMA4B2KP-KXR none, U2 ADPD4100BCBZR7 1, sensor plug J1 505070-2022 5, U5 SLG46826V 14, U12 DRV2605LYZFR 79, U7 NAND 102, U17 of the main board 190, U4 AS6221 200. The coil L2 (DFE18SAN1R0ME0L, 2,222) is at the end of its life, and the 22 µF CL21A226MAQNNNE of the charger is listed as obsolete, with 3.7 million left.
5. **Run the LOOPØ driver on the ADPD4100 evaluation board.** The chip gives a clean pulse there with a green LED. No run of the driver in `firmware/drivers` on it is recorded yet, only on our own model of the chip.
6. **Program the GreenPAK** ([greenpak.md](greenpak.md)) and run the sketch's test on it. The chip file is written and simulated, but was never on a real chip.
7. **32 MHz crystal** Y1 must be a 6 pF type.
8. **Radio filter of the charger.** L2, L3 and C32 to C35 keep the harmonics down. Leave none of them out.
9. **ST25R3916B.** Ask ST to confirm pins 29 and 31 on ground in I2C mode.

## Measure on the first board

| What | Why |
|---|---|
| Rise time of the radio's 1.8 V | Wrong timing can erase the radio's firmware for good |
| Antenna match on a worn pod: C18, L6, C19 | Simulated values: about a quarter of the power leaves the worn band, 15 % when it is soaked |
| ECG noise and size | The chip's maker gives no figure |
| ECG touch level | Learned while charging. A band charged only on the wrist does not find the finger: charge it once off the wrist, also after a restart |
| Infrared LED pin with the LEDs off | Close to its 3.6 V limit |
| Zero ohm link C41 | No datasheet says how many sparks an 0201 link survives |
| Charger pack: voltage while a USB cable is plugged in | By simulation at most 5.27 V at pin 12 of the CH32V003, which allows 5.5 V, with a bad cable and a high supply |
| Mains hum in the ECG | By simulation about a quarter of a beat. The app takes a steady hum out |
| Charger pack: radio noise with the USB cable in | Could be 10 dB over the limit by a rough calculation. Only a lab can tell |
| Light through the four bent guides | One bends by 45°, which is our limit |
| Motor drive level | The firmware's voltage limits were chosen for an earlier motor |
| Charging: tuning of both coils (C11, C13, C51), metal check, radio emissions | Only calculated and simulated ([charging.md](charging.md)) |

## Firmware

- **Light path.** Simulated only. Seven real tests are listed in [light-path.md](light-path.md). A loose band shows too much oxygen and cannot tell.
- Try the phone app with a real band. So far it has only talked to the firmware running on a computer, not over Bluetooth.
- Run it on the chip. It compiles for the Apollo4 and the CH32V003, and has never run on either.
- **Restart from the phone** works only as part of an update.
- Deep sleep: the battery estimate depends on it, and it has never run on a chip.
- **Update over Bluetooth** has only run on a computer. Try it on a board first: a power cut in the middle, and a firmware whose radio does not start.
- Breathing rate.
- How hard a double tap must be: set it on a real band.
- Try pulse, variability and sleep on people, beside a chest strap, still and moving.

## Case

- **The plastic frame's strength at the hooks of the band.** Print one and pull it.
- Tolerances. The [drawings](../mechanical/drawings) carry nominal sizes only.
- Seal test. The glue lip of the skin plate is 0.8 mm wide.
- Thinnest places in the pod roof are 0.51 and 0.55 mm.
- Pull test for the band lock and the grip of the charger pack.

## Legal

The board shape, part places and light layout follow the WHOOP 5.0 on purpose. I have not cleared patents, designs or trademarks for you. Ask a lawyer
in your country before you sell anything made from these files.
