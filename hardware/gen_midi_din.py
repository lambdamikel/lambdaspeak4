#!/usr/bin/env python3
"""MIDI DIN-5 socket footprint, from the manufacturer's drilling pattern.

Supersedes two earlier attempts. A community footprint was drawn for a
different part; Adafruit's CP-2350 package was the right shape but their
socket, not this one. This is the drilling diagram for the socket actually
being bought, which beats both.

It says: seven holes, all 1.5 mm, in three rows measured from a bottom
reference line --

    14.7   two pins,  10 mm apart   (pins 4 and 5)
    12.5   three pins, 15 mm apart  (pins 3, 2, 1)
     2.5   two support posts, 10 mm apart

so the pin rows are 2.2 mm apart and the posts sit 10.0 mm below the
three-pin row. The drawing's own dimensions check out against each other at
about 33 px/mm, which is the sort of thing worth confirming before trusting
a scanned diagram.

Two things this corrected:

  * The post diameter was a guess at 2.0 mm. It is 1.5 mm, like every other
    hole -- the drawing says "7-D1.5" and means it.
  * The post offset was measured off a photograph as 9.5 mm. It is 10.0.

And two things it confirmed: the posts are 10.0 mm apart, which a photograph
put at 10.03, and the pin rows are 15 and 10 mm, as Adafruit's package also
had them.

*** It is not an arc. *** A 180-degree DIN-5 is three pins on one row with
two above between them, and from the PCB side the holes read 3 5 2 4 1 left
to right -- the mirror of the 1 4 2 5 3 on the component side. Either
mistake is silent: the board assembles and MIDI is dead.
"""
D = 1.5                      # every hole, per "7-D1.5"

PADS = [                     # name, x, y  (origin: centre pin, KiCad Y down)
 ("3", -7.5,  0.0),
 ("2",  0.0,  0.0),
 ("1",  7.5,  0.0),
 ("5", -5.0, -2.2),
 ("4",  5.0, -2.2),
]
POSTS = [(-5.0, 10.0), (5.0, 10.0)]     # non-plated support posts

L = ['(footprint "MIDI_DIN5"', '\t(version 20241229)',
     '\t(generator "lambdaspeak4")', '\t(layer "F.Cu")',
     '\t(descr "5-pin DIN 180 degree MIDI socket, from the manufacturer '
     'drilling pattern: 7 holes at 1.5 mm, pin rows 15 and 10 mm and 2.2 mm '
     'apart, two support posts 10 mm apart and 10 mm below. From the PCB '
     'side the pins read 3 5 2 4 1 left to right.")',
     '\t(tags "MIDI DIN-5 socket")', '\t(attr through_hole)']
for name, x, y in PADS:
    L.append(f'\t(pad "{name}" thru_hole circle (at {x:.2f} {y:.2f}) '
             f'(size {D+0.8:.2f} {D+0.8:.2f}) (drill {D:.2f}) '
             f'(layers "*.Cu" "*.Mask"))')
for x, y in POSTS:
    L.append(f'\t(pad "" np_thru_hole circle (at {x:.2f} {y:.2f}) '
             f'(size {D:.2f} {D:.2f}) (drill {D:.2f}) (layers "*.Cu" "*.Mask"))')
# body: 20 wide x 19.7 tall, per the front view
for a,b,c,d in ((-10.0,-5.0,10.0,-5.0),(10.0,-5.0,10.0,14.7),
                (10.0,14.7,-10.0,14.7),(-10.0,14.7,-10.0,-5.0)):
    L.append(f'\t(fp_line (start {a} {b}) (end {c} {d}) '
             f'(stroke (width 0.12) (type solid)) (layer "F.SilkS"))')
L.append(')')
print("\n".join(L))
