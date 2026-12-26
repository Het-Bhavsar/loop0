# Contributing

Thanks for helping. Read the [README](README.md) and the [open items](docs/open-items.md) first. For anything larger than a
fix, open an issue before you spend time on it.

| Area | Where | Please include |
|---|---|---|
| Boards | `hardware/` | The changed `Loop0.epro2`, new PDFs, Gerbers, BOM and positions, and the rule check result |
| Case | `mechanical/` | STEP and STL, and how you checked the fit |
| Firmware | `firmware/` | Tests. `cd firmware/tests && make` must pass |
| SDK and protocol | `sdk/`, `protocol/` | A change to `protocol.json` changes the C, Python, JavaScript and Dart constants in the same pull request |
| Measurements | issues | Bench results, a photo of the setup, the raw data |

Rules:

- **Your own work only.** No files, photos or code taken from other products, no datasheets. Link to them.
- **The electrode circuit** (EL_A, EL_B, ECG_TOP) is a safety part. Say clearly when a change touches it. It then needs a new check by a qualified person.
- **No medical claims**, and nothing in the app or on the band that judges heart rhythm. `rhythm.py` is for research only.
- By contributing you agree to the licence of the folder you change.
