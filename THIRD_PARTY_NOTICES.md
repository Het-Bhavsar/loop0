# Third-party notices

LOOPØ's own work is copyright 2026 Het Bhavsar and licensed as the [README](README.md#licence) says. This page lists what others made.

## Stored in this repository

| What | Where | Licence |
|---|---|---|
| Ambiq nsx-physiokit 0.1.0, five modules, unchanged | `firmware/third_party/nsx-physiokit` | BSD-3-Clause, copyright 2026 Ambiq. Text beside the code |
| Component symbols, footprints and 3D bodies from the EasyEDA / LCSC library | inside the `.epro2` projects and STEP files | The terms of that library |

## Used to build, not stored here

| What | Used by | Licence |
|---|---|---|
| Zephyr 4.5.1 and its modules | Band firmware | Apache-2.0 and each module's own |
| Ambiq's chip support files | Band firmware | Ambiq's own. Fetched by the Zephyr build |
| Arm CMSIS-DSP | Band firmware | Apache-2.0 |
| ch32fun | Charger firmware | MIT |
| Ambiq's trained sleep model | Optional, `sdk/python/loop0/ambiq_sleep.py` | Not included. Its training data is non-commercial: read Ambiq's terms |

A built firmware image carries Ambiq's, Arm's and Zephyr's code and must carry their notices.

## Trademarks and photos

All product names belong to their owners and only identify parts or products. None of these companies is linked to LOOPØ or
approves of it. The WHOOP drawing in `docs` was made for this project from measurements of the photos in FCC filing
2AJ2X-WG50. The photos themselves belong to WHOOP and are not included.
