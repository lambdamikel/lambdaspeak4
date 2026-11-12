#!/usr/bin/env python3
"""Generate the LambdaSpeak 4 schematic, one flat sheet.

Perfect Paul II's style: symbols placed and connected by labels, not by wires
and buses. A global label sitting exactly on a pin's connection point is a
connection, so there is no routing to get subtly wrong -- and the netlist
that comes out can be diffed against netlist.py, which is the real check.
"""
import re, uuid, sys, math
import symlib
from netlist import by_net

U = lambda: str(uuid.uuid4())

# A symbol's UUID is what "Update PCB from Schematic" matches a footprint
# against. Generating a fresh one every run made every part look new, so
# KiCad deleted and re-placed all of them and any layout work was lost.
# Derive it from the reference instead and it is stable for ever.
NS = uuid.UUID("5ab0d0ae-4a1b-5f7e-9c2d-1a2b3c4d5e6f")
def stable(*parts):
    return str(uuid.uuid5(NS, ":".join(str(p) for p in parts)))
PROJECT = "lambdaspeak4"

# ref -> (lib_id, value, footprint, unit-count)
# DIN0207, a 1/4 W part on 7.62 mm pitch. Everything here is far below that:
# the LED segments dissipate 2.4 mW at 330 ohm and 2.7 mA, and R27-R34 carry
# nothing except during the 7 ns bus overlap. The first draft used DIN0411,
# a 1/2 W body on 12.70 mm pitch, which is 64 mm2 a resistor against 29 --
# 1183 mm2 across the 34 of them, for no reason.
FP_R   = "Resistor_THT:R_Axial_DIN0207_L6.3mm_D2.5mm_P7.62mm_Horizontal"
FP_C   = "Capacitor_THT:C_Disc_D7.0mm_W2.5mm_P5.00mm"
FP_CP  = "Capacitor_THT:CP_Radial_D5.0mm_P2.50mm"
FP_POT = "Potentiometer_THT:Potentiometer_Piher_PT-6-V_Vertical"
FP_SW  = "Button_Switch_THT:SW_PUSH_6mm"

PARTS = {
 "A1": ("core2350b:Core2350B", "Core2350B", "ls4:Core2350B", 1),
 "J1": ("cpc:CPC_EXPANSION_PORT", "CPC_MX4", "ls4:CPC464_CONNECTOR_3", 1),
 "U1": ("74xx:74LS245", "74LVC245", "Package_SO:SOIC-20W_7.5x12.8mm_P1.27mm", 1),
 "U2": ("ls4:74LVC245_A2B", "74LVC245", "Package_SO:SOIC-20W_7.5x12.8mm_P1.27mm", 1),
 "U3": ("ls4:74LVC245_A2B", "74LVC245", "Package_SO:SOIC-20W_7.5x12.8mm_P1.27mm", 1),
 "U4": ("ls4:74LVC245_A2B", "74LVC245", "Package_SO:SOIC-20W_7.5x12.8mm_P1.27mm", 1),
 "U5": ("74xx:74LS32",  "74LVC32",  "Package_SO:SOIC-14_3.9x8.7mm_P1.27mm", 5),
 # OK1 is a 6N137, on the 6N138 symbol: pins 2, 3, 5, 6 and 8 agree, and
 # pin 7 (6N137 enable, 6N138 base) is left open -- docs/board.md, MIDI.
 "OK1":("Isolator:6N138","6N137","Package_DIP:DIP-8_W7.62mm", 1),
 # 470R from the SIP assortment already on the shelf -- SIP-9 and SIP-5,
 # bussed, 1/8 W an element against the 1.9 mW each actually dissipates.
 "RN1":("Device:R_Network08","470R","Resistor_THT:R_Array_SIP9",1),
 "RN2":("Device:R_Network04","470R","Resistor_THT:R_Array_SIP5",1),
 "DS1":("bargraph:LED_Bargraph_10","LED_Bargraph_10","Package_DIP:DIP-20_W7.62mm_Socket",1),
 "J6": ("Connector:DIN-5_180degree","MIDI IN","ls4:MIDI_DIN5",1),
 "J7": ("Connector:DIN-5_180degree","MIDI OUT","ls4:MIDI_DIN5",1),
 "J8": ("Connector_Audio:AudioJack3","MP3 in","Connector_Audio:Jack_3.5mm_Ledino_KB3SPRS_Horizontal",1),
 "J9": ("Connector_Audio:AudioJack3","Line out","Connector_Audio:Jack_3.5mm_Ledino_KB3SPRS_Horizontal",1),
 "J11":("Connector_Generic:Conn_01x03","SWD","Connector_PinHeader_2.54mm:PinHeader_1x03_P2.54mm_Vertical",1),
 "LK1":("Connector_Generic:Conn_01x02","bypass A","Connector_PinHeader_2.54mm:PinHeader_1x02_P2.54mm_Vertical",1),
 "LK2":("Connector_Generic:Conn_01x02","bypass B","Connector_PinHeader_2.54mm:PinHeader_1x02_P2.54mm_Vertical",1),
 "U6": ("ls4:MCP6002","MCP6002","Package_DIP:DIP-8_W7.62mm_Socket",3),
 "J10":("Connector_Generic:Conn_01x05","USB 5V","Connector_PinHeader_2.54mm:PinHeader_1x05_P2.54mm_Vertical",1),
 "J2": ("Connector_Generic:Conn_01x04","UART 3V3","Connector_PinHeader_2.54mm:PinHeader_1x04_P2.54mm_Vertical",1),
 "J3": ("Connector_Generic:Conn_01x04","I2C 3V3","Connector_PinHeader_2.54mm:PinHeader_1x04_P2.54mm_Vertical",1),
 "J4": ("Connector_Generic:Conn_01x04","MP3 YX5300 5V","Connector_PinHeader_2.54mm:PinHeader_1x04_P2.54mm_Vertical",1),
 "J5": ("Connector_Generic:Conn_01x04","RTC DS3231 3V3","Connector_PinHeader_2.54mm:PinHeader_1x04_P2.54mm_Vertical",1),
 "RV1":("Device:R_Potentiometer","20k", FP_POT,1),
 "RV2":("Device:R_Potentiometer","10k", FP_POT,1),
 "SW1":("Switch:SW_Push","Reset", FP_SW,1),
 "SW3":("Switch:SW_Push","CPC reset", FP_SW,1),
 "SW4":("Switch:SW_Push","BOOTSEL", FP_SW,1),
 "SW2":("Switch:SW_DIP_x03","DIP x3","Button_Switch_THT:SW_DIP_SPSTx03_Slide_9.78x9.8mm_W7.62mm_P2.54mm",1),
 "D1": ("Device:D_Schottky","1N5817","Diode_THT:D_DO-41_SOD81_P10.16mm_Horizontal",1),
 # ROMDIS: the same 1N5817 as D1, so one part on the shelf does both.
 "D6": ("Device:D_Schottky","1N5817","Diode_THT:D_DO-41_SOD81_P10.16mm_Horizontal",1),
 "D4": ("Device:LED","READ","LED_THT:LED_D5.0mm",1),
 "D5": ("Device:LED","WRITE","LED_THT:LED_D5.0mm",1),
 "D2": ("Device:D","1N4148","Diode_THT:D_DO-35_SOD27_P7.62mm_Horizontal",1),
 # Schematic-only, no footprint, no BOM line -- see FLAGS below.
 "#FLG1":("power:PWR_FLAG","PWR_FLAG","",1),
 "#FLG2":("power:PWR_FLAG","PWR_FLAG","",1),
}

# ERC wants every power INPUT pin sitting on a net that some power OUTPUT
# pin drives, and the module's VBUS and GND pins are inputs. The USB
# receptacle used to do the driving: KiCad's USB_B_Micro declares its VBUS
# and GND as power outputs. A plain pin header's pins are all passive, so
# replacing the receptacle with a header left both rails undriven as far as
# ERC was concerned -- two errors about A1, for a board that had not changed
# electrically. The flags say what is actually true: these two rails are fed
# from off the card. They exist only on the sheet.
FLAGS = {"#FLG1": "VBUS", "#FLG2": "GND"}
SCH_ONLY = set(FLAGS)
RVALS = {"R1":"1k","R2":"1k","R3":"2k2","R14":"220R","R15":"220R",
         "R16":"10k","R17":"10k","R18":"4k7","R19":"220R","R20":"1k",
         "R21":"6k8","R22":"10k","R23":"22k","R24":"22k","R25":"10k","R26":"10k",
         "R35":"220R","R36":"220R",
         "R37":"10k"}                           # U1's DIR pull-up
for i in range(8): RVALS[f"R{27+i}"] = "100R"   # series, D0-D7
CVALS = {"C1":"10n","C2":"10n","C3":"10u","C9":"10u","C11":"47u","C12":"100n",
         "C13":"100n","C14":"10u","C16":"100n",
         # C15 and C17 sit in series with SOUND, whose DC bias comes from
         # the AY and is not a number we have. Non-polarised, so the
         # answer does not matter: 2.2 uF into 4.7 k is a 15 Hz corner.
         "C15":"2u2","C17":"2u2",
         # C18, at J4: the MP3 module's own reservoir. 100 uF, 10 V comes
         # in the same 5 mm can as the 10 uF parts, so the footprint is shared.
         "C18":"100u"}
for r in ("C4","C5","C6","C7","C8","C10"): CVALS[r] = "100n"

for r,v in RVALS.items(): PARTS[r] = ("Device:R", v, FP_R, 1)
for r,v in CVALS.items():
    pol = v.endswith("u")
    PARTS[r] = ("Device:C_Polarized" if pol else "Device:C", v,
                FP_CP if pol else FP_C, 1)

# Where each part comes from. Only links that have been followed and checked
# go here -- a wrong link in a bill of materials is worse than none, because
# it gets ordered from. Jellybeans (the 74LVC parts, the diodes, passives)
# carry no link: the part number is the identifier and any distributor has
# them.
LINKS = {
 "A1":  "https://www.waveshare.com/core2350b.htm",
 "J8":  "https://cdn-reichelt.de/documents/datenblatt/C160/KB3SPRS.pdf",
 "J9":  "https://cdn-reichelt.de/documents/datenblatt/C160/KB3SPRS.pdf",
 # The module that plugs into J4 -- a YX5300, which is what the CPC-side
 # software talks to. Catalex sold the original; this is the same board.
 "J4":  "https://www.amazon.com/DORHEA-YX5300-Control-Serial-Player/dp/B09QMBNKLT/",
 # And into J5: the ZS-042, DS3231 plus AT24C32. Checked against the pin
 # order this header is cut for.
 "J5":  "https://www.amazon.com/HiLetgo-AT24C32-Arduino-Without-Battery/dp/B00LX3V7F0/",
 # And into J10: a passive micro-B-to-DIP breakout, so the only USB part to
 # solder is a pin header. Pins come out in the receptacle's own order,
 # VCC D- D+ ID GND, which is what this header is wired for.
 "J10": "https://www.amazon.com/Pinboard-MELIFE-Interface-Adapter-Breakout/dp/B07W6T97HZ",
}

# pin -> net, from the netlist. The flags are not in netlist.py: they are
# not connections, and netlist.py is the record of what is wired to what.
PINNET = {}
for net, nodes in by_net.items():
    for n in nodes:
        PINNET[n] = net
for ref, net in FLAGS.items():
    PINNET[f"{ref}.1"] = net

def rot(px, py, r):
    if r == 0:   return  px,  py
    if r == 90:  return -py,  px
    if r == 180: return -px, -py
    return                py, -px

def sides(lid):
    """Which way a symbol's pins face, and the box they occupy.

    Everything downstream keys off this: labels run outward from a pin, so
    the reference and value text has to go the other way or it lands in the
    middle of whatever the labels are doing.
    """
    p = symlib.pins(lid)
    if not p: return False, False, (0.0, 0.0, 0.0, 0.0)
    xs = [x for _,_,x,_,_ in p]; ys = [y for _,_,_,y,_ in p]
    rots = {int(r) for *_, r in p}
    return bool(rots & {0, 180}), bool(rots & {90, 270}), \
           (min(xs), max(xs), min(ys), max(ys))

# A global label is its text at 1.27 mm plus the hexagon's two points.
# 0.85 and 3.2 were the first estimate and they were mean: the hexagons of
# adjacent columns ended up touching, which is only a drawing collision --
# a label connects at its anchor alone, and the netlist diff proves nothing
# merged -- but it made the sheet hard to read.
CH, TAIL = 1.00, 5.0

def label_room(ref):
    """How far this part's longest net name reaches past its pins.

    The first version allowed a flat 24 mm either side for every part, which
    is right for OK1_CATHODE and absurd for a decoupling cap wired to GND --
    and it spread the sheet over an A1 that was two thirds empty.
    """
    lid = PARTS[ref][0]
    names = [PINNET[k] for k in PINNET if k.split(".")[0] == ref]
    longest = max((len(n) for n in names), default=3)
    return longest*CH + TAIL

def unit_boxes(ref):
    """Each unit's own pin box and pin directions.

    symlib.pins() merges the units, which is fine for a one-unit part and
    useless for the four gates of a '32, where every unit sits at the same
    coordinates and only the pin numbers differ.
    """
    lid, units = PARTS[ref][0], PARTS[ref][3]
    seen, out = {}, []
    for u, _num, _n, x, y, r in symlib.unit_pins(lid):
        seen.setdefault(u, []).append((x, y, int(r)))
    for u in range(1, units+1):
        p = seen.get(u)
        if not p: out.append((0.0, 0.0, 0.0, 0.0, False, False)); continue
        xs = [x for x,_,_ in p]; ys = [y for _,y,_ in p]
        rots = {r for *_, r in p}
        out.append((min(xs), max(xs), min(ys), max(ys),
                    bool(rots & {0, 180}), bool(rots & {90, 270})))
    return out

def unit_offsets(ref):
    """Where each unit of a multi-unit part goes, relative to its anchor.

    Two columns, filled left to right: the four gates of a '32 land as a
    2x2 block with the power unit under them. A single row 18 mm wide was
    the first attempt and the gates overlapped -- a '32 gate is 15 mm
    across before you add the ROMDIS_OUT label hanging off its output.
    """
    boxes = unit_boxes(ref)
    if len(boxes) < 2: return [(0.0, 0.0)], 10.0, 10.0
    room, GAP, cols = label_room(ref), 6.35, 2
    rows = -(-len(boxes) // cols)

    def size(b):
        w = (b[1]-b[0]) + (2*room if b[4] else 0) + GAP
        h = (b[3]-b[2]) + (2*room if b[5] else 0) + GAP
        # The unit's own reference and value need the same room here as
        # extent() gives a whole part, or U5D's reference lands on U5B's
        # value one row up.
        if b[4] and not b[5]: h += 2*5.08
        if b[5] and not b[4]: w += 2*9.0
        return w, h

    # Rows and columns are sized one at a time. A flat cell taken from the
    # largest unit gave every row the 55 mm the power unit needs for its
    # two rails, and left the gates floating half a sheet apart.
    cw = [0.0]*cols; ch = [0.0]*rows
    for k, b in enumerate(boxes):
        r, c = divmod(k, cols)
        w, h = size(b)
        cw[c] = max(cw[c], round(w/1.27)*1.27)
        ch[r] = max(ch[r], round(h/1.27)*1.27)

    W, H = sum(cw), sum(ch)
    offs = []
    for k, _b in enumerate(boxes):
        r, c = divmod(k, cols)
        x = sum(cw[:c]) + cw[c]/2 - W/2
        y = sum(ch[:r]) + ch[r]/2 - H/2
        offs.append((round(x/1.27)*1.27, round(y/1.27)*1.27))
    return offs, W, H

def extent(ref):
    """Bounding box of a symbol's pins, plus room for the labels.

    A label runs outward from its pin, so a part with pins on top and bottom
    -- every resistor and capacitor, drawn vertically -- needs clear space
    above and below it too, or its labels collide with the next part up the
    column.
    """
    lid, units = PARTS[ref][0], PARTS[ref][3]
    if units > 1:
        _offs, w, h = unit_offsets(ref)
        return w, h
    horiz, vert, (x0, x1, y0, y1) = sides(lid)
    if not (horiz or vert): return 10.0, 10.0
    w, h, room = x1-x0, y1-y0, label_room(ref)
    if vert:  h += 2*room
    if horiz: w += 2*room
    big = (x1-x0) >= 20 and (y1-y0) >= 24
    if horiz and not vert: h += 2*4.0    # reference above, value below
    if vert and not horiz: w += 2*9.0    # reference and value alongside
    # A small part with pins on both axes prints its text beyond the labels,
    # so it needs that much again -- without it J6's reference sat on the
    # part above it.
    if horiz and vert and not big: h += 2*7.62
    return w, h

# Grouped by what a reader would look for together. The placer stacks each
# group into columns, sized from the symbols rather than guessed -- the first
# attempt used a flat 30 mm pitch and A1, at 68.6 mm tall, overlapped its
# neighbours so thoroughly that every pin shorted into one net.
GROUPS = [
 ("CPC bus",   ["J1"]),
 ("Buffers",   ["U1","U2","U3","U4","U5","D6","R37"]
               + [f"R{27+i}" for i in range(8)]),
 ("Module",    ["A1"]),
 ("Audio",     ["R1","C1","R2","C2","SW2","C3","RV1","R16","R17","J9",
                "R18","RV2","C15",
                "J8","R23","R24","C17","R25","R26",
                "U6","C16","LK1","LK2"]),
 ("MIDI",      ["OK1","D2","R19","R20","R14","R15","J6","J7"]),
 ("Headers",   ["J2","J3","J5","J4","C18","R21","R22","J11",
                "J10","SW1","SW3","SW4","C12"]),
 ("LED bar",   ["DS1", "RN1", "RN2", "D4", "R35", "D5", "R36"]),
 ("Power",     ["D1","C9","C11","R3","C4","C5","C6","C7","C8","C10",
                "C13","C14","#FLG1","#FLG2"]),
]

def place():
    """Stack each group into a column, wrapping when the page runs out."""
    # Labels now run outward from the pins, so a column needs clear space
    # either side of it -- a long net name like OK1_CATHODE is about 25 mm.
    PAGE_H, TOP, GAP = 420.0, 22.0, 6.0
    LABEL_ROOM, GROUP_GAP = 2.0, 8.0    # extent() already includes label room
    out, x = {}, 22.0
    for _name, refs in GROUPS:
        y, colw = TOP, 0.0
        for r in refs:
            w, h = extent(r)
            if y + h > PAGE_H:                 # next column within the group
                x += colw + 2*LABEL_ROOM; y, colw = TOP, 0.0
            # Snap to the 1.27 mm grid. Without this the symbol was written
            # at full precision and the label rounded to two decimals, so
            # they missed each other by five microns and nothing connected.
            cx, cy = x + w/2, y + h/2
            out[r] = (round(cx/1.27)*1.27, round(cy/1.27)*1.27)
            y += h + GAP
            colw = max(colw, w)
        x += colw + 2*LABEL_ROOM + GROUP_GAP   # gap between groups

    # Centre the whole drawing on the sheet. The column packer works from a
    # corner, so without this the parts sit against the top-left edge with a
    # third of an A2 blank beside them.
    SHEET_W, SHEET_H = 841.0, 594.0
    bx0 = min(v[0]-extent(r)[0]/2 for r,v in out.items())
    bx1 = max(v[0]+extent(r)[0]/2 for r,v in out.items())
    by0 = min(v[1]-extent(r)[1]/2 for r,v in out.items())
    by1 = max(v[1]+extent(r)[1]/2 for r,v in out.items())
    dx = round(((SHEET_W-(bx1-bx0))/2 - bx0)/1.27)*1.27
    dy = round(((SHEET_H-(by1-by0))/2 - by0)/1.27)*1.27
    return {r: (x+dx, y+dy) for r,(x,y) in out.items()}

def _unused_place():
    col = {
      # x,    y0,   refs (placed down the column)
      30:  (40,  ["J1"]),
      120: (40,  ["U1","U2","U3","U4"]),
      200: (40,  ["U5"]),
      280: (40,  ["A1"]),
      380: (40,  ["R1","R2","C1","C2","C3","RV1","R16","R17","J9","SW2","R18","RV2"]),
      450: (40,  ["OK1","D2","R19","R20","R14","R15","J6","J7","J2","J3"]),
      520: (40,  ["DS1"] + [f"R{i}" for i in range(4,14)]),
      570: (40,  ["D1","C9","C11","SW1","SW3","SW4","C12","J10","R3",
                  "C4","C5","C6","C7","C8","C10"]),
    }
    out, step = {}, 30
    for x,(y0,refs) in col.items():
        y = y0
        for r in refs:
            out[r] = (x, y)
            y += step
    return out

def main():
    pos = place()
    used = sorted({PARTS[r][0] for r in PARTS})
    L = ['(kicad_sch', '\t(version 20260306)', '\t(generator "lambdaspeak4")',
         '\t(generator_version "10.0")', f'\t(uuid "{stable("sheet")}")', '\t(paper "A1")',
         '\t(lib_symbols']
    for lid in used:
        L.append(symlib.definition(lid))
    L.append('\t)')

    missing = []
    for ref,(lid, val, fp, units) in sorted(PARTS.items()):
        if ref not in pos:
            missing.append(ref); continue
        sx, sy = pos[ref]
        pins = symlib.pins(lid)
        boxes = unit_boxes(ref) if units > 1 else None
        offs  = unit_offsets(ref)[0] if units > 1 else [(0.0, 0.0)]
        for unit in range(1, units+1):
            ux, uy = sx + offs[unit-1][0], sy + offs[unit-1][1]
            # Each unit is sized on its own. Taking the merged box put U5's
            # gate references 16 mm clear of their gates, because the part's
            # merged box is as tall as its power unit's two rails.
            if boxes:
                px0, px1, py0, py1, horiz, vert = boxes[unit-1]
            else:
                horiz, vert, (px0, px1, py0, py1) = sides(lid)
            # Reference and value go wherever the labels are not. A part with
            # pins on two sides -- the module, the buffers -- has a body big
            # enough to print them inside it. A connector's labels take the
            # left and right, so its text goes above and below; a resistor's
            # take above and below, so its text goes alongside.
            room = label_room(ref)
            big  = (px1-px0) >= 20 and (py1-py0) >= 24
            if horiz and vert and big:
                rx, ry, rj = ux, uy - 7.62, ""
                vx, vy, vj = ux, uy + 7.62, ""
            elif vert and horiz:
                # A small part with pins on both axes -- the USB socket, whose
                # Shield and GND names run up into the body. Clear the labels
                # above and below rather than printing over the symbol.
                rx, ry, rj = ux, uy - py1 - room - 5.08, ""
                vx, vy, vj = ux, uy - py0 + room + 5.08, ""
            elif horiz:
                rx, ry, rj = ux, uy - py1 - 3.81, ""
                vx, vy, vj = ux, uy - py0 + 3.81, ""
            else:
                # Alongside: 2.54 clears a resistor, whose body is a sliver
                # around the pin line, but not a power unit's rectangle.
                off = px1 + (7.62 if boxes else 2.54)
                rx, ry, rj = ux + off, uy - 1.27, " (justify left)"
                vx, vy, vj = ux + off, uy + 1.27, " (justify left)"
            L += [f'\t(symbol', f'\t\t(lib_id "{lid}")', f'\t\t(at {ux:.2f} {uy:.2f} 0)',
                  f'\t\t(unit {unit})', '\t\t(body_style 1)',
                  ('\t\t(exclude_from_sim no) (in_bom no) (on_board no)'
                   if ref in SCH_ONLY else
                   '\t\t(exclude_from_sim no) (in_bom yes) (on_board yes)'),
                  ('\t\t(in_pos_files no) (dnp no)' if ref in SCH_ONLY else
                   '\t\t(in_pos_files yes) (dnp no)'),
                  f'\t\t(uuid "{stable(ref, unit)}")',
                  f'\t\t(property "Reference" "{ref}" (at {rx:.2f} {ry:.2f} 0)'
                  f' (effects (font (size 1.27 1.27)){rj}))',
                  f'\t\t(property "Value" "{val}" (at {vx:.2f} {vy:.2f} 0)'
                  f' (effects (font (size 1.27 1.27)){vj}))',
                  f'\t\t(property "Footprint" "{fp}" (at {ux:.2f} {uy:.2f} 0)'
                  ' (hide yes) (effects (font (size 1.27 1.27))))',
                  f'\t\t(property "Datasheet" "{LINKS.get(ref, "")}"'
                  f' (at {ux:.2f} {uy:.2f} 0)'
                  ' (hide yes) (effects (font (size 1.27 1.27))))']
            for num,_,_,_,_ in pins:
                L.append(f'\t\t(pin "{num}" (uuid "{stable(ref, unit, "pin", num)}"))')
            L += ['\t\t(instances', f'\t\t\t(project "{PROJECT}"',
                  f'\t\t\t\t(path "/{{ROOT}}" (reference "{ref}") (unit {unit}))',
                  '\t\t\t)', '\t\t)', '\t)']

    nolabel, nc = [], []
    for ref,(lid, val, fp, units) in sorted(PARTS.items()):
        if ref not in pos: continue
        for unit, num, pname, px, py, prot in symlib.unit_pins(lid):
            sx, sy = pos[ref]
            du, dv = (unit_offsets(ref)[0][unit-1] if units > 1 else (0.0, 0.0))
            sx, sy = sx + du, sy + dv
            # netlist.py names some pins by number (U1.1, J1.40) and others by
            # signal (A1.GP0, J9.TIP), because that is how each part is
            # naturally described. Accept either.
            net = (PINNET.get(f"{ref}.{num}")
                   or PINNET.get(f"{ref}.{pname}")
                   or PINNET.get(f"{ref}.{pname.lstrip('~{').rstrip('}')}"))
            if net is None:
                # Deliberately unconnected -- the CPC signals this card
                # ignores, spare buffer channels, the module's debug pins.
                # KiCad wants that said explicitly or ERC calls each one an
                # error, and an ERC report full of expected errors is one
                # nobody reads.
                dx, dy = rot(px, py, 0)
                nc.append((sx + dx, sy - dy))
                nolabel.append(f"{ref}.{num} ({pname})"); continue
            dx, dy = rot(px, py, 0)
            lx, ly = sx + dx, sy - dy
            # A pin's rotation points from its connection end toward the
            # body, so a label wants the opposite: 180 degrees round, and it
            # runs away from the symbol instead of across it. Every label
            # used to be at 0, which sent them all rightwards through
            # whatever happened to be there.
            lrot = int((prot + 180) % 360)
            # Anchor the text so it reads outward from the pin. Left-anchored
            # for the two directions that run right or up, right-anchored for
            # the two that run left or down.
            just = "right" if lrot in (180, 270) else "left"
            L += [f'\t(global_label "{net}"', '\t\t(shape bidirectional)',
                  f'\t\t(at {lx:.2f} {ly:.2f} {lrot})',
                  f'\t\t(effects (font (size 1.27 1.27)) (justify {just}))',
                  f'\t\t(uuid "{stable(ref, unit, "label", num, net)}")', '\t)']
    for x, y in nc:
        L += [f'\t(no_connect (at {x:.2f} {y:.2f}) '
              f'(uuid "{stable("nc", f"{x:.2f}", f"{y:.2f}")}"))']
    L.append(')')
    out = "\n".join(L).replace("{ROOT}", "00000000-0000-0000-0000-000000000000")
    open(sys.argv[1] if len(sys.argv)>1 else "lambdaspeak4.kicad_sch","w").write(out)
    print(f"placed {len(pos)} of {len(PARTS)} parts", file=sys.stderr)
    if missing: print(f"NOT PLACED: {missing}", file=sys.stderr)
    print(f"{len(nolabel)} pins with no net", file=sys.stderr)
    if nolabel[:12]: print("  e.g.", nolabel[:12], file=sys.stderr)

if __name__ == "__main__":
    main()
