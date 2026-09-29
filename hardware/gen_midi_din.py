#!/usr/bin/env python3
"""MIDI DIN-5 socket footprint, from Adafruit's own board file.

Geometry lifted from the CP-2350 package in
adafruit/Adafruit-MIDI-FeatherWing-PCB -- the name is misleading, but it is
the DIN-5 footprint that board fits, and it is the socket in the kit photo.

It is *not* an arc. A 180-degree DIN-5 is three pins on one row with two
above between them, and the numbering runs 3 5 2 4 1 left to right seen from
this side -- the mirror of the 1 4 2 5 3 you read off the component side.
Getting that order wrong is silent: the board assembles and MIDI is dead.

Eagle's Y axis points up and KiCad's points down, so the Y values are
flipped, and the origin is moved to the centre pin.

The two non-plated support-post holes are not in Adafruit's package. They
sit on the far side of the pin row from the two-pin row, and are **9.4 mm
apart, measured with a caliper**.

Worth recording how close a photograph got: scaled against the outer signal
pins, whose 15.00 mm spacing is known exactly, the annotated image gave
10.03 mm -- 0.6 mm out, about 6%. The scale itself was right, since the same
calibration put the outer pins at -7.50 mm on the nose; the error was in
where the hand-drawn marks sat on the holes. Close enough to confirm which
holes were meant, not close enough to drill by.

At 9.4 mm they are *not* Adafruit's PE1/PE2, which sit at +/-5.00. The inner
pair stay as plated shield pads.

*** Two numbers are still estimates: the post DIAMETER, at 2.0 mm, and the
9.5 mm offset from the pin row, which is photo-derived and carries the same
6% uncertainty. ***
"""
PADS = [  # name, x, y (Eagle), drill, diameter
 ("1",   7.5, 10.0,   1.3208, 2.5),
 ("2",   0.0, 10.0,   1.3208, 2.5),
 ("3",  -7.5, 10.0,   1.3208, 2.5),
 ("4",   5.0, 12.5,   1.3208, 2.5),
 ("5",  -5.0, 12.5,   1.3208, 2.5),
 ("PE1",-2.5,  0.0,   1.3208, 2.1844),   # shield, plated
 ("PE2", 2.5,  0.0,   1.3208, 2.1844),   # shield, plated
]
# Support posts: non-plated, measured at +/-5.0 mm, same row as the shield
# pads. Diameter unconfirmed.
POSTS = [(-4.7, 0.0, 2.0), (4.7, 0.0, 2.0)]   # 9.4 mm apart, measured
Y0 = 10.0          # centre pin, becomes the origin

L = ['(footprint "MIDI_DIN5"', '\t(version 20241229)',
     '\t(generator "lambdaspeak4")', '\t(layer "F.Cu")',
     '\t(descr "5-pin DIN 180 degree MIDI socket. Geometry from Adafruit\'s '
     'MIDI FeatherWing (package CP-2350). Pins: three on one row, two above; '
     'left to right from this side they read 3 5 2 4 1. Four shield pads. '
     'Two non-plated support holes still to be added.")',
     '\t(tags "MIDI DIN-5 socket")', '\t(attr through_hole)']
for name, x, ey, drill, dia in PADS:
    y = Y0 - ey                                  # Eagle Y up -> KiCad Y down
    L.append(f'\t(pad "{name}" thru_hole circle (at {x:.2f} {y:.2f}) '
             f'(size {dia:.2f} {dia:.2f}) (drill {drill:.2f}) '
             f'(layers "*.Cu" "*.Mask"))')
for x, ey, drill in POSTS:
    y = Y0 - ey
    L.append(f'\t(pad "" np_thru_hole circle (at {x:.2f} {y:.2f}) '
             f'(size {drill:.2f} {drill:.2f}) (drill {drill:.2f}) (layers "*.Cu" "*.Mask"))')
for a,b,c,d in ((-10.5,-6.0,10.5,-6.0),(10.5,-6.0,10.5,12.0),
                (10.5,12.0,-10.5,12.0),(-10.5,12.0,-10.5,-6.0)):
    L.append(f'\t(fp_line (start {a} {b}) (end {c} {d}) '
             f'(stroke (width 0.12) (type solid)) (layer "F.SilkS"))')
L.append(')')
print("\n".join(L))
