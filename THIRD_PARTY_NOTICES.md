# Third-party notices

LOOPØ's own work is copyright 2026 Het Bhavsar and licensed as the [README](README.md#licence) says. This page lists what others made.

## Stored in this repository

| What | Where | Licence |
|---|---|---|
| Ambiq nsx-physiokit 0.1.0, five modules, unchanged | `firmware/third_party/nsx-physiokit` | BSD-3-Clause, copyright 2026 Ambiq. Text beside the code |
| TDK's driver for the ICM-45686, from Zephyr's hal_tdk, unchanged | `firmware/third_party/tdk-icm456xx` | BSD-3-Clause, copyright 2024 TDK InvenSense. Text beside the code |
| Numbers learned from *Motion and heart rate from a wrist-worn wearable and labeled sleep from polysomnography* 1.0.0, O. Walch, PhysioNet, [doi 10.13026/hmhs-py35](https://doi.org/10.13026/hmhs-py35) | `sdk/*/…sleep_model`, the sleep stages | ODC-By 1.0. The recordings are not included |
| Numbers learned from *AF Classification from a Short Single Lead ECG Recording: The PhysioNet/Computing in Cardiology Challenge 2017* 1.0.0, G. Clifford and others, [doi 10.13026/d3hm-sf11](https://doi.org/10.13026/d3hm-sf11) | `sdk/python/loop0/rhythm_model.json` | ODC-By 1.0. The recordings are not included |
| Red Hat Display and Red Hat Text, fonts | `app/phone/fonts` | SIL Open Font License 1.1. Text beside the fonts |
| Component symbols, footprints and 3D bodies from the EasyEDA / LCSC library | inside the `.epro2` projects and STEP files | The terms of that library |

## Used to build, not stored here

| What | Used by | Licence |
|---|---|---|
| Zephyr 4.5.1 and its modules | Band firmware | Apache-2.0 and each module's own |
| Ambiq's chip support files | Band firmware | Ambiq's own. Fetched by the Zephyr build |
| Arm CMSIS-DSP | Band firmware | Apache-2.0 |
| ch32fun | Charger firmware | MIT |
| Flutter | Phone app | BSD-3-Clause |
| universal_ble, share_plus, path_provider | Phone app | BSD-3-Clause |
| Ambiq's trained sleep model | Optional, `sdk/python/loop0/ambiq_sleep.py` | Not included. Its training data is non-commercial: read Ambiq's terms |

The finished files in `firmware/ready-to-flash` contain this code. The licences are listed and stored [there](firmware/ready-to-flash/README.md#what-is-inside).

## Trademarks and photos

All product names belong to their owners and only identify parts or products. None of these companies is linked to LOOPØ or
approves of it. The WHOOP drawing in `docs` was made for this project from measurements of the photos in FCC filing
2AJ2X-WG50. The photos themselves belong to WHOOP and are not included.
