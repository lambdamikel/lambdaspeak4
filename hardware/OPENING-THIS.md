# Opening the project

```sh
kicad hardware/lambdaspeak4.kicad_pro
```

Everything is project-local. `sym-lib-table` and `fp-lib-table` use
`${KIPRJMOD}`, so `lib/` travels with the project and there is nothing to
install or point at.

## To start the PCB

The board file is **empty on purpose** — no outline, no footprints. KiCad's
command line cannot build a board from a schematic, so that one step is
yours:

1. Open the project, then **Pcbnew**.
2. **Tools → Update PCB from Schematic** (`F8`), *Update footprints* ticked.
   All 82 parts arrive with the netlist attached.
3. Draw the outline on `Edge.Cuts`. Until then DRC says *"Board has malformed
   outline"*, which is the only violation an empty board has.

`J1`, the CPC connector, fixes everything else: it sets the card's edge and
which way round the board goes.

## What is already set up

| | |
|---|---|
| net classes | `Default` 0.25 mm; `Power` 0.8 mm, matching `GND`, `+3V3`, `VBUS`, `VCC` |
| track widths | 0.25 / 0.4 / 0.8 / 1.2 mm on the dropdown |
| vias | 0.8/0.4 and 1.2/0.6 |
| min clearance | 0.2 mm |

Starting points, not house rules — change them to suit your fab.

## The files

| | |
|---|---|
| `lambdaspeak4.kicad_sch` | the schematic, one A1 sheet |
| `lambdaspeak4.kicad_pcb` | empty board, ready for `F8` |
| `lambdaspeak4.net` | the netlist as KiCad exports it |
| `lambdaspeak4-bom.csv` | bill of materials, grouped by value |
| `lambdaspeak4-schematic.pdf` | the sheet, for reading away from KiCad |
| `lib/` | the symbols and footprints this project defines |

## Do not hand-edit the schematic

`gen_sch.py` writes it from `netlist.py`, and regenerating overwrites
anything done by hand. Change `netlist.py`, run `gen_sch.py`, then
`diff_netlist.py` to prove KiCad agrees — see `README.md`.

The **PCB is yours**: nothing generates or overwrites `lambdaspeak4.kicad_pcb`.
