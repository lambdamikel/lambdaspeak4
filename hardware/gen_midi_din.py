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

STILL MISSING: two non-plated support holes. They are not in Adafruit's
package and have to be measured off the real socket.
"""
PADS = [  # name, x, y (Eagle), drill, diameter
 ("1",   7.5, 10.0,   1.3208, 2.5),
 ("2",   0.0, 10.0,   1.3208, 2.5),
 ("3",  -7.5, 10.0,   1.3208, 2.5),
 ("4",   5.0, 12.5,   1.3208, 2.5),
 ("5",  -5.0, 12.5,   1.3208, 2.5),
 ("PE1",-5.0,  0.0,   1.3208, 2.1844),
 ("PE2",-2.5,  0.0,   1.3208, 2.1844),
 ("PE3", 2.5,  0.0,   1.3208, 2.1844),
 ("PE4", 5.0,  0.0,   1.3208, 2.1844),
]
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
for a,b,c,d in ((-10.5,-6.0,10.5,-6.0),(10.5,-6.0,10.5,12.0),
                (10.5,12.0,-10.5,12.0),(-10.5,12.0,-10.5,-6.0)):
    L.append(f'\t(fp_line (start {a} {b}) (end {c} {d}) '
             f'(stroke (width 0.12) (type solid)) (layer "F.SilkS"))')
L.append(')')
print("\n".join(L))
