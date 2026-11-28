# Opening the project

```sh
kicad hardware/lambdaspeak4.kicad_pro
```

Everything is project-local. `sym-lib-table` and `fp-lib-table` use
`${KIPRJMOD}`, so `lib/` travels with the project and there is nothing to
install or point at.

## Starting a board from scratch

The committed board is laid out and routed, so this is only for building one
again from nothing. KiCad's command line cannot create a board from a
schematic, so that step is always manual:

1. Open the project, then **Pcbnew**.
2. **Tools → Update PCB from Schematic** (`F8`), *Update footprints* ticked.
   All 80 parts arrive with the netlist attached. (The schematic holds 82
   symbols; two are power flags, which carry no footprint — see below.)
3. Draw the outline on `Edge.Cuts`. Until then DRC says *"Board has malformed
   outline"*, which is the only violation an empty board has.

`J1`, the CPC connector, fixes everything else: it sets the card's edge and
which way round the board goes.

## What is already set up

| | |
|---|---|
| `Default` | 0.25 mm track, 0.2 mm clearance, 0.8/0.4 vias — everything not named below |
| `Power` | 0.4 mm track, 0.2 mm clearance, 0.8/0.4 vias — `+3V3`, `VBUS`, `VCC` |
| `Audio` | 0.25 mm track, **0.3 mm clearance**, 0.8/0.4 vias — the 17 analog nets |
| track widths | 0.25 / 0.4 / 0.8 / 1.2 mm on the dropdown |
| min clearance | 0.2 mm |

**`Power` is 0.4 mm, not something heroic.** The module's regulator is taken
as 300 mA on `+3V3` (the PGA2350's rating; the Core2350B's is unconfirmed,
see [`../docs/board.md`](../docs/board.md), *Power*), and `VBUS` is estimated
to peak near 400 mA with the MP3 module running,
against the 880 mA a 0.25 mm track carries at a 10 °C rise. Wider track buys
tens of millivolts and costs routing space on a dense two-layer board.

**`Audio` spends its budget on clearance, not width.** Those signals are
microamps through 10–22 kΩ; width does nothing for them, and distance from
the digital side does. Freerouting honours per-class clearance from the DSN.

**The patterns are spelled out, not globbed.** `MP3_*` would swallow
`MP3_TX`, which is the UART line into `R21` and the one net that must not
join the analog group.

**`GND` is deliberately in `Default`, not `Power`** — it is poured on both
layers, so routing it as wide track would fight the autorouter for space and
then be made redundant by the zones.

## The files

| | |
|---|---|
| `lambdaspeak4.kicad_sch` | the schematic, one A1 sheet |
| `lambdaspeak4.kicad_pcb` | the board — **placed by hand, routed with Freerouting; no script generates it** |
| `lambdaspeak4.net` | the netlist as KiCad exports it |
| `lambdaspeak4-bom.csv` | bill of materials, grouped by value |
| `lambdaspeak4-schematic.pdf` | the sheet, for reading away from KiCad |
| `lambdaspeak4.dsn` | Specctra export, for the autorouter — regenerate it after *every* board change (made per routing run, not committed) |
| `lambdaspeak4.ses` | the routed session coming back from Freerouting (not committed) |
| `lib/` | the symbols and footprints this project defines |

`.dsn` and `.ses` are intermediates. Keep exactly one of each, here beside
the board, and never work from a copy in another directory.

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

### `F8` reads eeschema's memory, not the file

This is the one that costs an hour. *Update PCB from Schematic* syncs against
the schematic **eeschema currently has loaded**, not the one on disk. A KiCad
left open from before a `gen_sch.py` run will therefore push a stale design
onto the board — on 2026-10-01 it resurrected an `LK3` that had been deleted
two commits earlier, and reverted `SW2` to its old pole wiring, while
reporting success.

**Quit KiCad after running `gen_sch.py`, then reopen.** If it offers to save
the schematic on the way out, say no.

The symptom to watch for: `F8` adds or restores a part you know you removed.

## Autorouting, and getting the result back

[Freerouting](https://github.com/freerouting/freerouting) 2.4.1, as a
self-contained bundle with its own JRE (`freerouting-2.4.1-linux-x64`) — the
bare `.jar` of that release needs Java 25 and will not run on a system with 21.

```sh
# 1. Pcbnew:  File -> Export -> Specctra DSN  ->  hardware/lambdaspeak4.dsn

# 2. route it, from the repository's top level
/path/to/freerouting-2.4.1-linux-x64/bin/freerouting \
    -de "$PWD/hardware/lambdaspeak4.dsn" -mt 1

# 3. Freerouting:  File -> Export Specctra Session  ->  hardware/lambdaspeak4.ses
# 4. Pcbnew:       File -> Import -> Specctra Session
#                  Ctrl+S          <- the import alone does not save
#                  B               <- refill both GND zones
#                  Inspect -> Design Rules Checker
```

**Always `-mt 1`.** Freerouting's own log says multi-threaded optimisation
"is broken and it is known to generate clearance violations". A run that
produced 26 of them left one behind at 81 µm against a 200 µm rule — below
what most fabs will etch, and invisible at any sane zoom.

**Always pass `-de` with a full path.** Freerouting opens the DSN from its
own working directory, not yours. Two `lambdaspeak4.dsn` files in different
folders cost a full routing run that re-solved the old board and returned an
identical score of 975.67 — the giveaway was that the score matched the
previous run to two decimal places.

**The route exists only inside Freerouting** until *Export Specctra Session*.
Closing the window throws it away.

### Rev 3's route, and what to do again

* **Delete the two pours before exporting the DSN, and copy them back after.**
  Freerouting routes `GND` as track either way. The zone blocks are in the
  board at tag `rev3`; paste the two `(zone ...)` blocks back without their
  `(filled_polygon ...)`, with Pcbnew closed, then refill.
* **Route `J9_TIP` and `J9_RING` by hand first.** Freerouting left `R16.2` ->
  `R25.2` on `J9_TIP` unrouted on both rev 2 and rev 3. Drawn in Pcbnew before
  the export, the DSN carries them as fixed wiring and the router works
  around them. Keep `J9_TIP`'s bend 0.6 mm or more off the chamfered top-right
  edge: at 0.476 mm Freerouting flagged it against the 0.5 mm rule, which
  KiCad's DRC rounds to a pass.
* **Count vias in the `.ses`, not the popup.** Freerouting's window said 106;
  the exported session held 94.
* **Changing the via cost on a routed board does nothing.** The autorouter only
  routes what is unrouted; set it before the first pass, on a fresh DSN.

**Refill the zones before believing DRC.** Moving any via, pad or track
leaves the pours stale: the fill still has its cut-out where the item used to
be and solid copper where it now is. That reports as clearance violations of
exactly 0.0000 mm against copper that is not really there. Press `B` first.

### The ground pours

*The figures below were measured on rev 1's route (2026-10-02). Rev 2 and
rev 3 were routed again and not re-measured, so read them as indicative.*

Two zones, both on `GND`: `GND` on `B.Cu` and `GND_TOP` on `F.Cu`.

A single bottom-layer pour does not work on this board. `A1`, `U2` and `U3`
sit in a vertical band around x 181–204 that carries 1.47 m of `B.Cu` track —
44 % of all the bottom-layer copper in 23 % of the board's width — and no
pour gets through it at any clearance. The bottom plane comes out in two
halves of roughly 37 % each.

The `F.Cu` pour bridges that band, and the two bottom halves join through it
at eleven through-hole `GND` pads. Verified geometrically, not assumed.

Zone settings that matter, and why they are not the defaults:

| | |
|---|---|
| `connect_pads` clearance | **0.25 mm.** At KiCad's 0.5 the pour held 2.5x the required distance off every foreign track and covered only 33.9 % of the board; at 0.25 it reaches 43.2 %. |
| `thermal_gap` | **0.3 mm**, down from 0.5 — gives spokes room to form. Cleared four of seven starved thermals. |
| `min_thickness` | **0.2 mm**, so thin copper survives in the channels between tracks instead of being dropped. |
| `thermal_bridge_width` | 0.5 mm, left alone. Thermal reliefs stay: this is a hand-soldered through-hole board and solderability wins. |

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

## Checking the board without opening KiCad

With KiCad installed, `kicad-cli` is on the path:

```sh
kicad-cli pcb drc --severity-error --severity-warning \
    --output /tmp/drc.rpt lambdaspeak4.kicad_pcb
kicad-cli sch erc --severity-error --severity-warning \
    --output /tmp/erc.rpt lambdaspeak4.kicad_sch
```

With the AppImage, put it in front: `./kicad-10.0.6-x86_64.AppImage kicad-cli
sch erc …` runs the same command.

Zones can be refilled from the CLI after all: `kicad-cli pcb drc
--refill-zones --save-board` fills them, runs DRC and writes the board (with
Pcbnew closed). There is no CLI for *Update PCB from Schematic* or Specctra DSN
export — those are GUI-only.

Two things to know when parsing the board file directly:

* **KiCad 10 writes `(net "GND")` with no net index.** A pattern expecting
  `(net 12 "GND")` silently matches nothing and makes a correct board look
  broken.
* **A pad's centre sits inside its own thermal cut-out**, so a
  point-in-polygon test at the pad centre reports "not in the zone" for every
  thermally-relieved pad. Sample a ring around it instead.
