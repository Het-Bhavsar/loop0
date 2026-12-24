# Firmware of the slide-on charger
For the CH32V003F4U6 on `Loop0_charger`. **It has never run on a chip.** The logic is in `src/charger_sm.c`, the chip in `src/main.c`.

- `make test`: the logic on this computer. `tools/build.sh`: the image, in Docker. It takes 2,608 of 16,384 bytes.
- Slide the pack on: after 0.3 s the 5 V supply and the transmitter start, and the level shows for 5 s. Slide it off: power stops at once.
- Full: it stops, and looks again every 2 hours. Fault: three tries, a minute apart, then it gives up until the pack is taken off. Never longer than 4 hours in one go.
- It stops at 3.20 V of the cell under load and starts again at 3.50 V. These steps are ordinary Li-ion values, not measured on the 602040 cell.
- Button: shows the level.

The transmitter IP6829 tells the firmware what happens through its two light pins (datasheet 11.7, p. 11). How long it blinks at power-up is not in the datasheet: measure it. Ask Injoinic which program the chip comes with, since the lights depend on it.
