# Hardware

The schematic is drawn in KiCad 10. This directory holds the netlist it is
generated from and checked against, plus the library pieces that are not in
KiCad's own collection.

## What is here

| | |
|---|---|
| `netlist.py` | the authoritative netlist — 110 nets, 286 connections, generated rather than typed |
| `core2350b_pins.py` | the module's signal list, from Waveshare's interface diagram |
| `lib/cpc.kicad_sym` | converted from LambdaSpeak 1.5's rescue library |
| `lib/ls4.pretty/` | project footprints, starting with the CPC connector |

## Symbols: what exists and what has to be drawn

**From KiCad's own libraries.** `74xx:74LS245` for U1–U4 — the LVC part
shares the pinout, so the symbol is the LS one with the value field changed.
`74xx:74LS32` for U5 the same way. `Isolator:6N138` and `Isolator:H11L1`
for OK1, `Switch:SW_DIP_x02` for SW2, `Connector:DIN-5_180degree` for the
MIDI sockets, and the usual passives.

**From the rescue library**, converted out of LambdaSpeak 1.5's legacy
`.lib` format: `CPC_EXPANSION_PORT`, and useful company — `POT`, `SW_Push`,
`Audio-Jack-5`, `D_Schottky_Small`, `R_Network08`.

**Still to draw:** the Core2350B module symbol, and a ten-segment bar graph,
which KiCad has no symbol for.

## Two things that were verified rather than assumed

**The CPC connector's pin numbering.** The `CPC_EXPANSION_PORT` symbol was
extracted and compared pin by pin against the table in
[`../docs/board.md`](../docs/board.md): pin 1 SND, 2 GND, 3 A15 … 48 /EXP,
49 GND, 50 CLK4. They agree. That table came from reading LambdaSpeak 3's
schematic and checking it against CPCWiki; this is a third source, and it is
a symbol that has been on a board that works.

**The '245 pinout.** `netlist.py` places the A side on pins 2–9 and the B
side on 18–11, bit 0 first. KiCad's symbol names them A0–A7 and B7–B0 and
puts DIR on 1 and CE on 19, which is the same arrangement under different
names.

## The footprint that cannot be drawn yet

The Core2350B is a 25.40 mm square with a two-ring perimeter of pads at
2.54 mm pitch — outer ring spanning 25.40, inner 22.86. The geometry is
known; **which pad carries which signal is not**. Waveshare publish the
signal list and the dimensions, but not a numbered pad map, and
reconstructing one from a photograph of the silkscreen is the kind of guess
that stays invisible until a board is built and nothing works.

It wants two minutes with a real module.
