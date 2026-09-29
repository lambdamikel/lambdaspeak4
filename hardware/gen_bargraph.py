#!/usr/bin/env python3
"""A ten-segment LED bar graph symbol. KiCad has none.

Ten independent LEDs in a DIP-20: anodes on pins 1..10, cathodes on 11..20,
same index order, which is the common arrangement.

*** Check this against the part actually bought. *** Bar graph pinouts are
not standardised -- some parts pair pin n with pin 21-n instead, reversing
the cathode order. DS1 sits in a socket, so a part wired the other way can
simply be turned round, at the cost of the segment order reversing with it.
"""
import sys
N, PITCH, W = 10, 2.54, 12.7

L = ['(kicad_symbol_lib', '\t(version 20241209)', '\t(generator "lambdaspeak4")',
     '\t(symbol "LED_Bargraph_10"',
     '\t\t(exclude_from_sim no) (in_bom yes) (on_board yes)',
     '\t\t(property "Reference" "DS" (at 0 %.2f 0) (effects (font (size 1.27 1.27))))' % (N*PITCH/2+2.54),
     '\t\t(property "Value" "LED_Bargraph_10" (at 0 %.2f 0) (effects (font (size 1.27 1.27))))' % (-N*PITCH/2-2.54),
     '\t\t(property "Footprint" "Package_DIP:DIP-20_W7.62mm" (at 0 0 0) (effects (font (size 1.27 1.27)) (hide yes)))',
     '\t\t(symbol "LED_Bargraph_10_0_1"']
top = N*PITCH/2
for i in range(N):
    y = top - PITCH*i - PITCH/2
    # diode triangle and bar, drawn small so ten fit without crowding
    L += ['\t\t\t(polyline (pts (xy -1.27 %.2f) (xy 1.27 %.2f) (xy -1.27 %.2f) (xy -1.27 %.2f))'
          % (y+1.02, y, y-1.02, y+1.02),
          '\t\t\t\t(stroke (width 0.2) (type default)) (fill (type none)))',
          '\t\t\t(polyline (pts (xy 1.27 %.2f) (xy 1.27 %.2f))' % (y+1.02, y-1.02),
          '\t\t\t\t(stroke (width 0.2) (type default)) (fill (type none)))']
L += ['\t\t\t(rectangle (start %.2f %.2f) (end %.2f %.2f)' % (-W/2, top, W/2, -top),
      '\t\t\t\t(stroke (width 0.254) (type default)) (fill (type none)))',
      '\t\t)', '\t\t(symbol "LED_Bargraph_10_1_1"']
for i in range(N):
    y = top - PITCH*i - PITCH/2
    for name, num, x, rot in ((f"A{i+1}", i+1, -W/2-2.54, 0),
                              (f"K{i+1}", i+11, W/2+2.54, 180)):
        L += [f'\t\t\t(pin passive line (at {x:.2f} {y:.2f} {rot}) (length 2.54)',
              f'\t\t\t\t(name "{name}" (effects (font (size 1.27 1.27))))',
              f'\t\t\t\t(number "{num}" (effects (font (size 1.27 1.27))))',
              '\t\t\t)']
L += ['\t\t)', '\t)', ')']
print("\n".join(L))
print(f"10 segments, anodes 1..10, cathodes 11..20", file=sys.stderr)
