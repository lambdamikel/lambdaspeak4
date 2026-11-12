#!/usr/bin/env python3
"""Waveshare Core2350B signal list, from Waveshare's own interface diagram
(Core2350B0-details-inter.jpg) and schematic.

This is the SYMBOL data -- signal names and their logical grouping -- and it
is definitive. It is NOT footprint data: which physical pad carries which
signal still needs the silkscreen on a real board, and guessing there is the
one error that stays invisible until the card is built.

Physically the module is a 25.40 mm square with a two-ring perimeter of
pads at 2.54 mm pitch -- outer ring spanning 22.86 mm, inner ring 17.78 mm.
The schematic's "four 8x2 headers" P1..P4 are one per edge, not four
separate connectors.
"""

# Waveshare group these by edge. GND appears several times.
EDGES = {
 "P1": ["GND"] + [f"GP{i}" for i in range(15)],                 # 16
 "P3": [f"GP{i}" for i in range(15, 30)] + ["GND"],             # 16
 "P4": ["GP30", "GND"] + [f"GP{i}" for i in range(31, 45)],     # 16
 "P2": ["GP45", "GP46", "GP47", "BOOTSEL", "SWDIO", "SWCLK",
        "USB_DM", "USB_DP", "RUN", "3V3_EN", "ADC_VREF",
        "3V3", "VBUS", "GND", "GND", "GND"],                    # 16
}

POWER  = {"3V3", "VBUS", "GND", "3V3_EN", "ADC_VREF", "RUN"}
DEBUG  = {"SWDIO", "SWCLK", "BOOTSEL"}
USB    = {"USB_DM", "USB_DP"}

# Notes that matter for this design specifically.
NOTES = {
 "GP47": "the PSRAM chip select on the 2/8 MB variants -- not freely usable",
 "GP45": "was the one free GPIO; since given to the D4/D5 activity LEDs",
 "GP39": "THE MODULE'S OWN LED IS ON THIS PIN. Found by bisection on the "
         "bench, 2026-10-16, not from any Waveshare document -- drive GP39 "
         "high with nothing else fitted and the module lights up. It is the "
         "SSA1 segment of DS1 here, so that one segment of the bar has the "
         "module's LED permanently in parallel with it",
 "USB_DM": "brought out, so a USB socket can live on the carrier board",
 "USB_DP": "brought out, so a USB socket can live on the carrier board",
 "RUN":   "reset; SW1 pulls it to ground",
}

if __name__ == "__main__":
    total = 0
    for edge, sigs in EDGES.items():
        print(f"{edge}  ({len(sigs)} pins)")
        for s in sigs:
            kind = ("power" if s in POWER else "debug" if s in DEBUG
                    else "usb" if s in USB else "gpio")
            note = NOTES.get(s, "")
            print(f"   {s:9s} {kind:6s} {note}")
        total += len(sigs)
    print(f"\n{total} pins total")
    gp = sorted({s for v in EDGES.values() for s in v if s.startswith("GP")},
                key=lambda x: int(x[2:]))
    print(f"{len(gp)} GPIO: GP{gp[0][2:]}..GP{gp[-1][2:]}")
