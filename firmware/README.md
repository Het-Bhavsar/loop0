# Firmware

**Want to flash, not build? Take the finished files in [`ready-to-flash/`](ready-to-flash).**

| Folder | |
|---|---|
| `core/` | Portable logic: pulse, ECG, touch, lights, logs, protocol, variability, motion filter, sleep |
| `drivers/` | ADPD4100 light and ECG front end, MT29F4G NAND, charging current of the BQ21061, double tap |
| `app/` | The Zephyr 4.5.1 app |
| `boards/` | Board definition for the main board |
| `charger/` | The charger pack, CH32V003 and ST25R3916B |
| `greenpak/` | The watchdog chip: its file, and an Arduino sketch that programs and tests it |
| `ready-to-flash/` | Finished files for every chip, with the commands |
| `third_party/` | Ambiq's nsx-physiokit, and TDK's motion chip driver for the tests. Unchanged, BSD-3-Clause |
| `tests/` | `make` runs everything on a PC, against models of the chips |

Both compile for their chips. Neither has ever run on one. How to build: [build-and-test.md](../docs/build-and-test.md).
