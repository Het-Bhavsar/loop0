# Ready to flash
Finished files, no compiler needed. **None of them has ever run on a real LOOPØ board**: they are tested on a computer only.

| Chip | File | Goes to | Tool |
|---|---|---|---|
| Band, U1 (Apollo4 Blue Plus) | `band.hex` | 0x18000, already in the file | J-Link |
| Band with update over Bluetooth | `band_with_update.hex` | 0x18000 and 0x28000, already in the file | J-Link |
| the same, for later updates | `band_update.bin` | sent by the phone app | none |
| Charger, U4 (CH32V003F4U6) | `charger.bin` | start of flash | WCH-LinkE with minichlink |
| the same in the other format | `charger.hex` | start of flash | WCH-LinkE with WCH's own program. minichlink cannot read it |
| GreenPAK, U5 (SLG46826V) | `greenpak.hex` | the chip's settings memory | an ESP32, next line |
| ESP32 that programs the GreenPAK | `greenpak_programmer_esp32.bin` | 0x0 | esptool |

Band firmware 0.12.0. Check your download first:

```bash
shasum -a 256 -c SHA256SUMS
```

## Band
Which file? **Take `band.hex` if you build your own band.** `band_with_update.hex` accepts updates only when they are signed with the key of this
project, so your own changes would need the cable or [your own key](../../docs/build-and-test.md#with-update-over-bluetooth).

Connect the J-Link to the SWD test pads on the main board: SWDIO, SWCLK, GND and 1.8 V as the reference voltage. Then:

```bash
JLinkExe -device AMA4B2KP-KXR -if SWD -speed 1000 -autoconnect 1
```

and at its prompt, one line at a time:

```
loadfile band.hex
r
g
```

Do not erase the whole chip. Ambiq's own boot code sits below 0x18000.

## Charger
Connect the WCH-LinkE to SWIO (TP1), GND and the pack's supply. The tool is [minichlink](https://github.com/cnlohr/ch32fun/tree/master/minichlink).

```bash
minichlink -w charger.bin flash -b
```

Once per chip, so that the error light works (pin 1 is the reset pin when the chip is new):

```bash
minichlink -D
```

## GreenPAK
Do this before the chip is soldered to the board. Wiring and parts: [greenpak.md](../../docs/greenpak.md#program-a-chip). Load the ESP32 once. This overwrites what is on it:

```bash
esptool --chip esp32 --baud 460800 write_flash 0x0 greenpak_programmer_esp32.bin
```

Open its serial port at 115200. Press `p` to write the chip and `t` to test it. The chip's settings are inside the program already.
`greenpak.hex` is the same data for other programmers. A chip with one failed test line does not go on a board.

## What is inside
Built from the sources in this repository: [`app`](../app), [`core`](../core), [`charger`](../charger), [`greenpak`](../greenpak). They also contain code by others:

| In | From | Licence |
|---|---|---|
| Band | Zephyr 4.5.1, MCUboot, zcbor, Mbed TLS, CMSIS, Ambiq's nsx-physiokit | Apache 2.0 ([text](../LICENSE)); nsx-physiokit [BSD](../third_party/nsx-physiokit) |
| Band | AmbiqSuite, TDK's motion chip driver, picolibc | BSD type: [ambiq](licences/ambiq.txt), [tdk](licences/tdk.txt), [picolibc](licences/picolibc.txt) |
| Charger | ch32fun | MIT: [ch32fun](licences/ch32fun.txt) |
| ESP32 programmer | [Arduino core for the ESP32, 2.0.16](https://github.com/espressif/arduino-esp32/tree/2.0.16) | LGPL 2.1 and Apache 2.0. Our sketch is [here](../greenpak/loop0_greenpak_programmer), so you can build it with another version |
