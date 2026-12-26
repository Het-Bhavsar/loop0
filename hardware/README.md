# Boards

> Read the [open items](../docs/open-items.md) before you order.

| Folder | Board | Parts |
|---|---|---|
| [main-board](main-board) | 18.4 × 27.7 mm, 8 layers, 0.8 mm, both sides | 100, and bare lands that stay empty |
| [sensor-board](sensor-board) | 4 layers, 0.4 mm, rigid-flex in one piece | 56 |
| [charging-coil](charging-coil) | 2-layer flex, 3 turns | 1 winding, 4 pads |
| [charger-board](charger-board) | 34 × 43 × 1.0 mm, 4 layers, coil in the copper | 87 |

The original is one EasyEDA Pro project, [`easyeda/Loop0.epro2`](easyeda/Loop0.epro2). It holds all four boards, each with its own schematic and PCB:
`1 Main board`, `2 Sensor board`, `3 Charging coil`, `4 Charger pack`.

Every part of every board, with maker, part number and order code: **[parts-list.md](parts-list.md)**.

Each board folder holds:

| | |
|---|---|
| `schematic/` | The same schematic as PDF, drawn for reading, and as Altium `.SchDoc` |
| `pcb/` | PDF of every copper layer, drawn from the Gerbers, STEP with every part as a block, renders, and the layout as Altium `.PcbDoc` |
| `production/` | Gerbers and drills, BOM with maker, part number and LCSC code, positions, IPC-D-356 netlist |

## Checks

- Schematic, board and netlist compared pin by pin: no differences on any board.
- EasyEDA's rule check: 0 errors on any board.
- Nets rebuilt from the Gerbers: nothing open, nothing shorted.
- No solder paste on contacts, test pads and wire pads.
- Tracks, gaps, holes and rings measured against the limits the makers publish: main, coil and charger against [JLCPCB's](https://jlcpcb.com/help/article/hdi-pcb-capabilities-faq), the sensor board against [PCBWay's](https://www.pcbway.com/advanced-pcb-capabilities.html).
- Every power track wide enough for its current: under 5 °C of warming and under 3 % lost, by calculation.

## Read before you talk to a board maker

- **Sensor board, rigid-flex.** JLCPCB does not make rigid-flex, so it is drawn for PCBWay. Ask in writing about 0.08 mm tracks, copper 0.2 mm from the edge and holes 0.5 mm from the bend. Only the tail bends, from the board edge to the plug. Only layers 2 and 3 run through it. `Drill_PTH_Top_to_Inner1.DRL` holds marks that are not holes: leave that file out and open the cover over the plug's pads.
- **Main board.** 0.8 mm, HDI, 0.35 mm ball pitch, 0.08 mm tracks. Holes in pads filled and capped. Ask JLCPCB in writing about 0.25 mm pads on 0.1 mm laser holes and the hole spans L1-L3, L5-L8 and L6-L8. Layer 1 to layer 2 must be 0.07 to 0.10 mm, or the antenna moves.
- **Coil.** 1 oz copper, 0.2 mm thick, two tight folds in the tail.
- **Charger.** Two grounds, PGND and GND, that meet only in R9. It measures the transmitter's current: do not join them.
- **Tuning.** C11, C13 on the charger and C51 on the sensor board are calculated values. So are C18, L6 and C19 on the main board, for the antenna. Set them on the first real coils, with the pack on the band.
- **Soldered by hand:** cell wires, motor wires, coil tail, and RT1 of the charger, a bead on wires that is taped to the cell. Do not let the machine place RT1.
- **LED4** on the sensor board: pin 1 is the cathode, as in the maker's drawing. Some shop libraries have it the other way round.
- **Check every diode, LED and chip in the maker's placement preview.** The positions follow our own footprints. A shop's library can turn a part differently.
- **Lines without a code** say why in the column for the maker: `NO PART` is a pad on the board, `NOT FITTED` stays empty, `OPEN` is one of the [open items](../docs/open-items.md).
