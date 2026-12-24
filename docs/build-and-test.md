# Build and test

## On your computer

```bash
cd firmware/tests && make          # core, sensor driver, NAND, health code. Needs a C compiler
cd firmware/charger && make test   # charger logic
cd sdk/python && python3 test_sdk.py && python3 test_scores.py   # after firmware/tests, needs Node.js for the second
cd sdk/js && node test.js
```

## Band firmware

Zephyr 4.5.1 and an Arm toolchain. From a Zephyr workspace:

```bash
west build -b loop0 <this repo>/firmware/app -- -DBOARD_ROOT=<this repo>/firmware
```

Add `-DCONFIG_LOOP0_SIM_AFE=y` for made-up signals without a sensor board. The current version has not been built for the chip yet, so expect to fix something.

## Charger firmware

`firmware/charger/README.md`. CH32V003, built with ch32fun.

## Boards

Import the `.epro2` in EasyEDA Pro (File → Import). Do not order before [open-items.md](open-items.md) is settled.

## Putting a band together

1. Program and test the GreenPAK, then have the boards assembled.
2. Solder the motor and the coil's tail to the sensor board, and the cell's wires to J2 on the main board. **Plus is the pad marked 1.**
3. Build the lock into the bar and bond the frame to the shell, with its two pins. They have different lengths: `stud` feeds the radio, `stud_ground` is ground.
4. Press in the four light guides. They are all different, 1 to 4.
5. Put in the main board, then motor and cell, then the sensor board. Fold its tail once and plug it in.
6. Screw on the skin plate. `skin_plate_test` has holes for brass charging pads, for a first bench unit. **Never use those pads and the charger pack together.**
7. Slide in the band. The lock must click.

First power-up on a bench supply set to 3.8 V with a 50 mA limit, no cell, nobody touching the frame. Check 1.8 V before anything else.
