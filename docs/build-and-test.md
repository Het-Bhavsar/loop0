# Build and test

## On your computer

```bash
cd firmware/tests && make                  # band: core, drivers, main loop, health code. Needs a C compiler
python3 journey.py                         # there: the whole band, from pairing to a night of sleep
cd firmware/charger && make test           # charger pack
cd sdk/python && for t in test_*.py; do python3 $t; done    # after firmware/tests. test_scores.py needs Node.js
cd sdk/js && node test.js
cd sdk/dart && dart pub get && dart test   # the Dart SDK comes with Flutter
cd app/phone && flutter test               # every screen, against the firmware core
```

What each test does: [testing.md](testing.md). GitHub runs them with every change.

Finished files for every chip, nothing to build: [`firmware/ready-to-flash`](../firmware/ready-to-flash).

## Band firmware

Zephyr 4.5.1 with SDK 1.0.1. From a Zephyr workspace:

```bash
west build -b loop0 <this repo>/firmware/app -- -DBOARD_ROOT=<this repo>/firmware
```

It compiles: 168 KB of flash, 136 KB of RAM. It has never run on a board. Useful options, after the `--`:

| | |
|---|---|
| `-DCONFIG_LOOP0_SIM_AFE=y` | Made-up signals, for a board without its sensor board |
| `-DCONFIG_LOOP0_CHARGE_MA=…` and `-DCONFIG_LOOP0_CHARGE_MV=…` | Charging current and end voltage. They are 50 mA and 4200 mV, for the 120 mAh cell in [parts.md](parts.md). **For another cell take them from its datasheet** |

### With update over Bluetooth

This adds the boot loader MCUboot. It starts only firmware signed with your key. Make the key once, keep it off the internet and keep a second copy: **without it you cannot update your bands, and whoever has it can.**

```bash
python3 bootloader/mcuboot/scripts/imgtool.py keygen -k ~/loop0.pem -t ecdsa-p256
west build -b loop0 --sysbuild <this repo>/firmware/app -- -DBOARD_ROOT=<this repo>/firmware -DSB_CONFIG_BOOT_SIGNATURE_KEY_FILE='"/full/path/loop0.pem"'
```

- Put both parts on a new band once, by cable: `west flash`. From then on `app/zephyr/zephyr.signed.bin` can go over Bluetooth, from the app or any MCUmgr client.
- Only a paired phone may send one, and only with the band on its charger or above 30 %.
- A new firmware is on trial until it has run for 30 seconds with the phone connected. If it never gets there, the next start brings the old one back.
- `cd firmware/tests && python3 test_boot.py` runs MCUboot's own code on your computer and cuts the power at every step of an update. It needs the Zephyr workspace.
- To free a band from its phone: on the charger, double tap four times within ten seconds. The lights come on and it buzzes.

## Phone app

[`app/phone/README.md`](../app/phone/README.md). It also runs without a band, on made-up data.

## Charger firmware

[`firmware/charger/README.md`](../firmware/charger/README.md). CH32V003, built with ch32fun.

## Boards

Import [`Loop0.epro2`](../hardware/easyeda/Loop0.epro2) in EasyEDA Pro (File → Import). It holds all four boards. Do not order before [open-items.md](open-items.md) is settled.

## Putting a band together

1. Program and test the GreenPAK ([greenpak.md](greenpak.md)), then have the boards assembled.
2. Solder the motor and the coil's tail to the sensor board, and the cell's wires to J2 on the main board. **Plus is the pad marked 1.**
3. Build the lock into the bar and bond the frame to the shell, with the antenna strip and the steel finger pad in it. Check that both arms of the strip and the lead of the pad touch the board. Glue all seams shut: they keep out water and sparks.
4. Press in the four light guides. They are all different, 1 to 4.
5. Put in the main board, then motor and cell, then the sensor board. Fold its tail once and plug it in.
6. Screw on the skin plate. `skin_plate_test` has holes for brass charging pads, for a first bench unit. **Never use those pads and the charger pack together.**
7. Slide in the band. The lock must click.

First power-up on a bench supply set to 3.8 V with a 50 mA limit, no cell, nobody touching the metal. Check 1.8 V before anything else.
