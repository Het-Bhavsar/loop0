# Boards

> **For review. Do not order yet:** [open items](../docs/open-items.md).

| Folder | Board | Parts |
|---|---|---|
| [main-board](main-board) | 18.4 × 27.7 mm, 8 layers, 0.5 mm, both sides | 95, and bare lands that stay empty |
| [sensor-board](sensor-board) | 4 layers, rigid-flex in one piece | 63 |
| [charging-coil](charging-coil) | 2-layer flex, 2 × 12 turns | 1 winding, 3 pads |
| [charger-board](charger-board) | 34 × 43 × 1.0 mm, 4 layers, coil in the copper | 74 |

Each folder holds:

| | |
|---|---|
| `easyeda/` | EasyEDA Pro project with schematic and PCB. This is the original |
| `schematic/` | The same schematic as PDF, drawn for reading, and as Altium `.SchDoc` |
| `pcb/` | PDF of every layer, STEP, renders, and the layout as Altium `.PcbDoc` |
| `production/` | Gerbers and drills, BOM, positions, IPC-D-356 netlist |

## Checks

- Schematic, board and netlist compared pin by pin: no differences on any board.
- EasyEDA's rule check: 0 errors on any board.
- Nets rebuilt from the Gerbers: nothing open, nothing shorted.
- No solder paste on contacts, test pads and wire pads.

## Read before you talk to a board maker

- **Sensor board.** Only the tail bends, from the board edge to the plug. Only layers 2 and 3 run through it. `Drill_PTH_Top_to_Inner1.DRL` holds marks that are not holes: leave that file out and open the cover over the plug's pads.
- **Main board.** 0.5 mm finished, 0.35 mm ball pitch, 0.076 mm track and gap, blind and buried vias of several kinds. Get it confirmed in writing.
- **Coil.** 2 oz copper, 0.25 mm thick at most, two tight folds in the tail.
- **Soldered by hand:** cell wires, motor wires, coil tail.
