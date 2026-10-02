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
   All 77 parts arrive with the netlist attached. (The schematic holds 79
   symbols; two are power flags, which carry no footprint — see below.)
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
| `lambdaspeak4.kicad_pcb` | the board — **hand-laid, never generated** |
| `lambdaspeak4.net` | the netlist as KiCad exports it |
| `lambdaspeak4-bom.csv` | bill of materials, grouped by value |
| `lambdaspeak4-schematic.pdf` | the sheet, for reading away from KiCad |
| `lib/` | the symbols and footprints this project defines |

## After a schematic change, without losing the layout

`F8` again. It matches footprints to symbols **by UUID**, and `gen_sch.py`
derives every UUID from the reference and pin name, so a regenerated
schematic hands back the same UUIDs and every footprint keeps its position,
orientation and tracks.

| tick | |
|---|---|
| **Update footprints** | yes — a part whose footprint changed is swapped in place, keeping its position |
| **Delete footprints with no symbols** | yes, if a part was *removed*; this is what takes it off the board |
| Re-link footprints by reference designator | **no.** It is for boards whose UUIDs have diverged. These have not, and re-linking would discard the match that is working |

Then **Edit → Cleanup Tracks & Vias** if a deleted part left stubs behind.

## The two power flags

`#FLG1` and `#FLG2` are `PWR_FLAG` symbols on `VBUS` and `GND`. ERC wants
every power *input* pin to sit on a net that some power *output* pin drives,
and the module's `VBUS` and `GND` pins are inputs — so without the flags ERC
reports two errors on `A1` for a board that is wired correctly. They are
schematic-only: no footprint, no BOM line, nothing on the PCB.

They used not to be needed. KiCad's `USB_B_Micro` symbol declares its `VBUS`
and `GND` as power outputs, so the receptacle drove both rails for free;
replacing it with a plain header, whose pins are all passive, left them
undriven as far as ERC could tell.

## Do not hand-edit the schematic

`gen_sch.py` writes it from `netlist.py`, and regenerating overwrites
anything done by hand. Change `netlist.py`, run `gen_sch.py`, then
`diff_netlist.py` to prove KiCad agrees — see `README.md`.

The **PCB is yours**: nothing generates or overwrites `lambdaspeak4.kicad_pcb`.
