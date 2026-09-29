#!/usr/bin/env python3
"""Generate the Core2350B symbol and footprint from one pad map.

The map was read off a physical board -- Waveshare publish the signal list
and the board dimensions but no numbered pad map, and guessing one from a
photograph is the sort of error that stays invisible until a card is built.

It validates three ways: 36 + 28 = 64 pads, GPIO 0..47 present exactly once
each, and the eleven signal types with six grounds. All three hold.

Geometry, from Waveshare's dimension drawing: a 25.40 mm square, pads at
2.54 mm pitch, outer ring ten a side spanning 22.86 mm, inner ring eight a
side spanning 17.78 mm -- exactly one pitch inside.
"""
import sys

OUTER = ("G 0 VB 3E RU U+ U- BS 47 G"      # top,    L->R, 10 incl both corners
         " 45 44 42 40 38 36 34 32"        # right,  T->B,  8
         " G 30 29 27 25 23 21 19 17 G"    # bottom, R->L, 10 incl both corners
         " 15 14 12 10 8 6 4 2").split()   # left,   B->T,  8
INNER = ("1 3V G AV SC G SD 46"            # top,    L->R,  8 incl both corners
         " 43 41 39 37 35 33"              # right,  T->B,  6
         " 31 28 26 24 22 20 18 16"        # bottom, R->L,  8 incl both corners
         " 13 11 9 7 5 3").split()         # left,   B->T,  6

PITCH = 2.54
OUT_HALF = 11.43      # 22.86 / 2
IN_HALF  = 8.89       # 17.78 / 2
BOARD    = 25.40

LONG = {"G":"GND", "VB":"VBUS", "3V":"+3V3", "3E":"3V3_EN", "RU":"RUN",
        "AV":"ADC_VREF", "U+":"USB_DP", "U-":"USB_DM", "SC":"SWCLK",
        "SD":"SWDIO", "BS":"BOOTSEL"}

def ring(labels, half, per_side_tb, per_side_lr):
    """Walk a ring clockwise from the top-left corner, returning (x, y, label)."""
    pos, i = [], 0
    for k in range(per_side_tb):                       # top, left to right
        pos.append((-half + k*PITCH, -half)); i += 1
    for k in range(1, per_side_lr+1):                  # right, top to bottom
        pos.append((half, -half + k*PITCH))
    for k in range(per_side_tb):                       # bottom, right to left
        pos.append((half - k*PITCH, half))
    for k in range(1, per_side_lr+1):                  # left, bottom to top
        pos.append((-half, half - k*PITCH))
    assert len(pos) == len(labels), f"{len(pos)} positions vs {len(labels)} labels"
    return [(x, y, l) for (x, y), l in zip(pos, labels)]

def build():
    o = ring(OUTER, OUT_HALF, 10, 8)
    n = ring(INNER, IN_HALF,   8, 6)
    pads = []
    for idx, (x, y, lab) in enumerate(o + n, start=1):
        name = f"GP{lab}" if lab.isdigit() else LONG[lab]
        pads.append((idx, x, y, name, lab))
    return pads

def check(pads):
    gp = sorted(int(l) for _,_,_,_,l in pads if l.isdigit())
    assert len(pads) == 64,             f"{len(pads)} pads"
    assert gp == list(range(48)),       "GPIO not 0..47 exactly once"
    gnd = sum(1 for _,_,_,_,l in pads if l == "G")
    assert gnd == 6,                    f"{gnd} grounds"
    return f"64 pads, GPIO 0..47 complete, {gnd} grounds"

def footprint(pads):
    L = ['(footprint "Core2350B"',
         '\t(version 20241229)',
         '\t(generator "lambdaspeak4")',
         '\t(layer "F.Cu")',
         '\t(descr "Waveshare Core2350B, RP2350B module. 25.4 mm square, 64 pads '
         'in two rings at 2.54 mm; outer 10 a side spanning 22.86, inner 8 a side '
         'spanning 17.78. Pad map read from a physical board.")',
         '\t(tags "RP2350B module Waveshare Core2350B")',
         '\t(attr through_hole)']
    for idx, x, y, name, _ in pads:
        L.append(f'\t(pad "{idx}" thru_hole circle (at {x:.2f} {y:.2f}) '
                 f'(size 1.70 1.70) (drill 1.00) (layers "*.Cu" "*.Mask"))')
    h = BOARD/2
    for a,b,c,d in ((-h,-h,h,-h), (h,-h,h,h), (h,h,-h,h), (-h,h,-h,-h)):
        L.append(f'\t(fp_line (start {a} {b}) (end {c} {d}) '
                 f'(stroke (width 0.12) (type solid)) (layer "F.SilkS"))')
    c = h + 0.25
    for a,b,cc,d in ((-c,-c,c,-c), (c,-c,c,c), (c,c,-c,c), (-c,c,-c,-c)):
        L.append(f'\t(fp_line (start {a} {b}) (end {cc} {d}) '
                 f'(stroke (width 0.05) (type solid)) (layer "F.CrtYd"))')
    L.append(')')
    return "\n".join(L)

def symbol(pads):
    """Pins grouped by what they are, not by where they sit on the module:
       GPIO down the two sides, supplies on top, system and USB below."""
    by = {name: idx for idx, _, _, name, _ in pads}
    gnds = [idx for idx, _, _, name, _ in pads if name == "GND"]

    left  = [(f"GP{i}", by[f"GP{i}"]) for i in range(24)]
    right = [(f"GP{i}", by[f"GP{i}"]) for i in range(24, 48)]
    top   = [(n, by[n]) for n in ("+3V3", "VBUS", "3V3_EN", "ADC_VREF")]
    bot   = [(n, by[n]) for n in ("RUN", "BOOTSEL", "SWDIO", "SWCLK",
                                  "USB_DP", "USB_DM")] + [("GND", g) for g in gnds]
    assert len(left)+len(right)+len(top)+len(bot) == 64

    # The body has to be wide enough for the twelve pins along the bottom --
    # the first attempt was 30.48 and the last two ran off the right edge,
    # straight through GP46 and GP47 -- and tall enough that the vertical
    # top and bottom pin names have clear body to run into. PAD rows of
    # empty body at each end give ADC_VREF and BOOTSEL somewhere to go.
    PITCH, PAD = 2.54, 4
    W = (max(len(top), len(bot)) + 4) * PITCH
    H = (max(len(left), len(right)) + 1 + 2*PAD) * PITCH
    x0, y0 = -W/2, H/2

    def spread(seq):
        """Centre a row of pins on the body, on the 1.27 mm grid."""
        span = (len(seq)-1) * PITCH
        return [-span/2 + k*PITCH for k in range(len(seq))]
    L = ['(kicad_symbol_lib', '\t(version 20241209)', '\t(generator "lambdaspeak4")',
         '\t(symbol "Core2350B"',
         '\t\t(exclude_from_sim no) (in_bom yes) (on_board yes)',
         '\t\t(property "Reference" "A" (at 0 %.2f 0) (effects (font (size 1.27 1.27))))' % (y0+2.54),
         '\t\t(property "Value" "Core2350B" (at 0 %.2f 0) (effects (font (size 1.27 1.27))))' % (-y0-2.54),
         '\t\t(property "Footprint" "ls4:Core2350B" (at 0 0 0) (effects (font (size 1.27 1.27)) (hide yes)))',
         '\t\t(symbol "Core2350B_0_1"',
         '\t\t\t(rectangle (start %.2f %.2f) (end %.2f %.2f)' % (x0, y0, -x0, -y0),
         '\t\t\t\t(stroke (width 0.254) (type default)) (fill (type background)))',
         '\t\t)', '\t\t(symbol "Core2350B_1_1"']

    def pin(name, num, x, y, rot, etype="bidirectional"):
        L.append(f'\t\t\t(pin {etype} line (at {x:.2f} {y:.2f} {rot}) (length 2.54)')
        L.append(f'\t\t\t\t(name "{name}" (effects (font (size 1.27 1.27))))')
        L.append(f'\t\t\t\t(number "{num}" (effects (font (size 1.27 1.27))))')
        L.append('\t\t\t)')

    for k,(n,num) in enumerate(left):
        pin(n, num, x0-2.54, y0-PITCH*(k+1+PAD), 0)
    for k,(n,num) in enumerate(right):
        pin(n, num, -x0+2.54, y0-PITCH*(k+1+PAD), 180)
    for x,(n,num) in zip(spread(top), top):
        # +3V3 is the module regulator's output, and it is what feeds the
        # buffers, the opto and the LED bar -- declaring it an input left
        # the whole 3.3 V rail with nothing driving it as far as ERC knew.
        et = "power_out" if n == "+3V3" else "power_in"
        pin(n, num, x, y0+2.54, 270, et)
    for x,(n,num) in zip(spread(bot), bot):
        et = "power_in" if n == "GND" else "bidirectional"
        pin(n, num, x, -y0-2.54, 90, et)
    L += ['\t\t)', '\t)', ')']
    return "\n".join(L)


if __name__ == "__main__":
    pads = build()
    print(check(pads), file=sys.stderr)
    if "--footprint" in sys.argv:
        print(footprint(pads))
    elif "--symbol" in sys.argv:
        print(symbol(pads))
    else:
        for idx, x, y, name, _ in pads:
            print(f"{idx:3d}  ({x:7.2f},{y:7.2f})  {name}")
