# Case

STEP and STL of every part, in millimetres. Nothing has been printed, milled or measured yet, and there are no drawings with tolerances.

<p align="center"><img src="../docs/images/sketches/exploded.png" alt="Exploded sketch" width="70%"></p>

| Folder | What |
|---|---|
| `assembly/` | The whole pod, with its band, and with the charger pack on it |
| `pod/` | Each part of the pod |
| `charger-pack/` | Each part of the slide-on charger |

| Part | Material in the design |
|---|---|
| `frame` | 316L steel, dark coating that conducts. It is the antenna and an ECG contact, so ask for the coating's resistance |
| `pod_shell`, `skin_plate`, `bar_insert` | Dark PA12 |
| `optical_window` | Polycarbonate, with the black `light_wall` around the LEDs |
| `light_guide_1` to `_4` | Polycarbonate. All four differ |
| `stud`, `stud_ground` | 0.7 mm steel pins from the frame to the board. Different lengths, do not swap them |
| `lock`, `band_plate` | 301 stainless, full hard |
| `skin_plate_test` | For a first bench unit with brass charging pads. Never use those and the charger pack together |

The lock and the grip of the charger are my own design, not a copy of WHOOP's clasp or battery pack.
