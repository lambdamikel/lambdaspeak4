# KiCad parts

**Superseded.** This footprint is the first draft, generated from the
dimension drawing on 2026-09-25, before the pad map was read off a physical
board. The board uses `ls4:Core2350B`, which
[`../hardware/gen_core2350b.py`](../hardware/gen_core2350b.py) generates
with its symbol from that pad map, into
[`../hardware/lib/ls4.pretty/`](../hardware/lib/ls4.pretty/). Its
description in `lambdaspeak4.kicad_pcb` reads "Pad map read from a physical
board". The file is kept for the record below; do not place it.

## `Waveshare_Core2350B.kicad_mod`

No library exists for this module -- the RP2350 KiCad repositories all cover
the bare QFN-80 chip, and Waveshare's own resource archive contains software
examples and no mechanical files at all. So this one is generated.

**The geometry is exact**, derived from Waveshare's dimension drawing and
cross-checked against the pitch:

| | |
|---|---|
| board | 25.40 × 25.40 mm |
| outer ring | 22.86 mm square — 36 pads |
| inner ring | 17.78 mm square — 28 pads |
| pitch | 2.54 mm |
| ring spacing | 2.54 mm |
| board edge to outer pad centre | 1.27 mm |

22.86 is 9 × 2.54 exactly, and 17.78 is 22.86 − 2 × 2.54, so every figure
falls on the grid. The drawing's second 2.54 annotation, on the right-hand
side, is the ring-to-ring spacing and is what fixes the inner row.

**Pad numbering is positional, not electrical.** Pads 1–36 run clockwise
around the outer ring from the top-left corner, then 37–64 around the inner
ring the same way. Pad 1 is drawn square, and the silkscreen has a chamfer
at that corner.

That is deliberate: the module's own silkscreen prints the GPIO number
beside every pad, and reading those off a real board is more reliable than
anything transcribed from a photograph. The four *corner* pads in particular
are ambiguous in the published images, because it is not clear which edge's
header they belong to.

**So: place the footprint, then assign signals from the board itself.**
(Done -- see the note at the top.) What follows is the guess made before
that, kept for the record and **wrong**: on the real module GP0 is on the
outer ring, second pad of the top row, and GP1 inside it, and the top edge
carries GP0, GP1, GP46 and GP47 but not GP45. `gen_core2350b.py`'s pad map and `docs/board.md` are
right. The guess was that the schematic's header groups are the
guide —

| header | edge | carries |
|---|---|---|
| `P1` | left | GP0–GP14 |
| `P2` | top | GP45, GP46, GP47, `RUN`, `BOOTSEL`, USB, power |
| `P3` | bottom | GP15–GP29 |
| `P4` | right | GP30–GP44 |

— and within `P1`, `P3` and `P4` the pattern is: **odd pins on the outer
ring, even pins on the inner**, with pin 1 at the start of the run. `P1`
pin 1 is `GND` at the top-left corner, pin 2 is GP0 just inside it, pin 3 is
GP2 below pin 1. That much is legible in Waveshare's photograph.

`docs/board.md` has the full signal-to-GPIO mapping for this design.
