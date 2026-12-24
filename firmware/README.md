# Firmware

| Folder | |
|---|---|
| `core/` | Portable logic: pulse, ECG, touch, lights, logs, protocol, variability, motion filter, sleep |
| `drivers/` | ADPD4100 light and ECG front end, MT29F4G NAND |
| `app/` | The Zephyr 4.5.1 app |
| `boards/` | Board definition for the main board |
| `charger/` | The charger pack, CH32V003 |
| `third_party/` | Ambiq's nsx-physiokit, unchanged, BSD-3-Clause |
| `tests/` | `make` runs everything on a PC, against models of the chips |

It has never run on the band. How to build: [build-and-test.md](../docs/build-and-test.md).
