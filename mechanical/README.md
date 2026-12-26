# Case

STEP of every part, and STL of the parts you can print, in millimetres. Drawings with the main sizes as PDF. Nothing has been printed, milled or measured yet, and no tolerances have been agreed with a shop.

<p align="center"><img src="../docs/images/sketches/exploded.png" alt="Exploded sketch" width="70%"></p>

| Folder | What |
|---|---|
| `drawings/` | One sheet per part, with sizes: [pod](drawings/Loop0_E8_Pod_Drawings.pdf), [charger pack](drawings/Loop0_E8_Charger_Pack_Drawings.pdf) |
| `assembly/` | The whole pod, with its band, and with the charger pack on it |
| `pod/` | Each part of the pod |
| `charger-pack/` | Each part of the slide-on charger |

| Part | Material in the design |
|---|---|
| `frame` | Dark PA12. How strong it is at the hooks of the band is not known: print one and pull it first |
| `finger_contact`, `finger_lead` | 316L steel pad in the long side, touched for an ECG, and its lead to the board |
| `antenna_strip` | Copper alloy, 0.12 mm, gold or tin plated. Two spring arms reach the board |
| `skin_electrode` | 316L steel, two of them, the second is its mirror |
| `pod_shell`, `skin_plate`, `bar_insert` | Dark PA12 |
| `optical_window` | Polycarbonate, with the black `light_wall` around the LEDs |
| `light_guide_1` to `_4` | Polycarbonate. All four differ |
| `light_window_1` to `_4` | Polycarbonate pane in the bar, with milky resin poured into the slot of the frame. One body in the file |
| `lock`, `band_plate` | 301 stainless, full hard |
| `band_tongue` | Glass epoxy, sewn into the knit |
| `lock_tab` | Dark PA12, moulded onto the lock so that no metal of the lock touches the wrist |
| `knit_band` | Stretch knit that does not soak up water |
| Screws | 2 × M1.2 in the skin plate, 4 × M1.6 in the pack |
| `pack_base`, `pack_lid`, `pack_button` | Dark PA12 |
| `pack_light_rod` | Polycarbonate |
| `pack_grip_strip`, `pack_slide_pad` | Soft TPU grip, slippery pad |
| `skin_plate_test` | For a first bench unit with brass charging pads. Never use those and the charger pack together |

The lock and the grip of the charger are my own design, not a copy of WHOOP's clasp or battery pack.
