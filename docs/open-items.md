# Open items

No LOOPØ board has been built. The one bench test so far, the ADPD4100 on its evaluation board, is on the [front page](../README.md#bench-tests). These come first.

## Safety, before anyone wears or touches a powered band

1. **The electrode circuit needs approval by a qualified person.** R3 to R7 and C10 to C16 on the sensor board, and the line ECG_TOP from the frame across both boards.
   Keep at least 0.18 mm from electrode tracks to every supply and LED track.
2. **Battery.** Small shop cells come without a datasheet, often without proof of a protection circuit, and with labels that cannot be true for their size. Buy one with papers.
   Never use a swollen or damaged cell.
3. **Heat while charging.** The skin side has to be measured before anyone charges the band on the wrist.
4. **Static.** People touch the frame, so a spark goes straight into the radio match. D5 is there for that. Test 8 kV contact, 15 kV air.
5. **Skin contact.** Steel and nickel release (EN 1811), sweat, sealing: not tested.

## Before ordering boards

1. **Main board.** 8 layers in 0.5 mm, 0.35 mm ball pitch, 0.076 mm track and gap, blind and buried vias. Get a written yes and the layer stack from the maker. At 0.6 mm the pod does not close.
2. **Sensor board.** Rigid-flex, which JLCPCB did not offer when this was written. The files cannot say which part bends: it is the tail, from the board edge to the plug, and only layers 2 and 3 run through it.
   The drill file from layer 1 to layer 2 holds marks at the plug that are not holes. Tell the maker.
3. **Bare lands.** XL1, XG1 to XG3, XS1 to XS11 on the front and 41 pads on the back of the main board stay empty.
4. **Order codes.** The BOMs have maker part names, but most lines have no shop code yet.
5. **Run the LOOPØ driver on the ADPD4100 evaluation board.** The chip gives a clean pulse there with a green LED. No run of the driver in `firmware/drivers` on it is recorded yet, only on our own model of the chip.
6. **Program the GreenPAK** ([greenpak.md](greenpak.md)). Its design file does not exist yet.
7. **32 MHz crystal** Y1 must be a 6 pF type.

## Measure on the first board

| What | Why |
|---|---|
| Rise time of the radio's 1.8 V | Wrong timing can erase the radio's firmware for good |
| Antenna match on a worn pod: C18, L6, C19 | The values come from a simulation made before the case was reshaped. Loosely fitted band plates are the worst case |
| ECG noise and size | The chip's maker gives no figure |
| Infrared LED pin with the LEDs off | Close to its 3.6 V limit |
| Noise on VDDAUDA | Ambiq asks for a quiet supply there. Ours is the switching one |
| Light through the four bent guides | One bends by 45°, which is our limit |
| Motor drive level | The firmware's voltage limits were chosen for an earlier motor |
| Charging current, resonance, metal check | Only calculated |

## Firmware

- Build it for the chip. It was tested on a PC only since the raw log and the health code were added.
- **Update over Bluetooth.** Do not hand out bands without it.
- Restart from the phone, double tap, breathing rate.
- Try pulse, variability and sleep on people, beside a chest strap, still and moving.

## Case

- Drawings with tolerances for the shops.
- Seal test. The glue lip of the skin plate is 0.8 mm wide.
- Thinnest places in the pod roof are 0.51 and 0.55 mm.
- Pull test for the band lock and the grip of the charger pack.

## Legal

The board shape, part places and light layout follow the WHOOP 5.0 on purpose. I have not cleared patents, designs or trademarks for you. Ask a lawyer
in your country before you sell anything made from these files.
