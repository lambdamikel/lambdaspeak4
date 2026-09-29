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
PROJECT = "lambdaspeak4"

# ref -> (lib_id, value, footprint, unit-count)
FP_R   = "Resistor_THT:R_Axial_DIN0411_L9.9mm_D3.6mm_P12.70mm_Horizontal"
FP_C   = "Capacitor_THT:C_Disc_D7.0mm_W2.5mm_P5.00mm"
FP_CP  = "Capacitor_THT:CP_Radial_D5.0mm_P2.50mm"
FP_POT = "Potentiometer_THT:Potentiometer_Piher_PT-6-V_Vertical"
FP_SW  = "Button_Switch_THT:SW_PUSH_6mm"

PARTS = {
 "A1": ("core2350b:Core2350B", "Core2350B", "ls4:Core2350B", 1),
 "J1": ("cpc:CPC_EXPANSION_PORT", "CPC_MX4", "ls4:CPC464_CONNECTOR_3", 1),
 "U1": ("74xx:74LS245", "74LVC245", "Package_SO:SOIC-20W_7.5x12.8mm_P1.27mm", 1),
 "U2": ("74xx:74LS245", "74LVC245", "Package_SO:SOIC-20W_7.5x12.8mm_P1.27mm", 1),
 "U3": ("74xx:74LS245", "74LVC245", "Package_SO:SOIC-20W_7.5x12.8mm_P1.27mm", 1),
 "U4": ("74xx:74LS245", "74LVC245", "Package_SO:SOIC-20W_7.5x12.8mm_P1.27mm", 1),
 "U5": ("74xx:74LS32",  "74LVC32",  "Package_SO:SOIC-14_3.9x8.7mm_P1.27mm", 5),
 "OK1":("Isolator:6N138","6N138","Package_DIP:DIP-8_W7.62mm", 1),
 "DS1":("bargraph:LED_Bargraph_10","LED_Bargraph_10","Package_DIP:DIP-20_W7.62mm",1),
 "J6": ("Connector:DIN-5_180degree","MIDI IN","Connector_DIN:DIN-5_Lumberg_1601_09_Horizontal",1),
 "J7": ("Connector:DIN-5_180degree","MIDI OUT","Connector_DIN:DIN-5_Lumberg_1601_09_Horizontal",1),
 "J9": ("Connector_Audio:AudioJack3","Line out","Connector_Audio:Jack_3.5mm_PJ320E_Horizontal",1),
 "J10":("Connector:USB_B_Micro","USB","Connector_USB:USB_Micro-B_Amphenol_10103594-0001LF_Horizontal",1),
 "J2": ("Connector_Generic:Conn_01x04","UART","Connector_PinHeader_2.54mm:PinHeader_1x04_P2.54mm_Vertical",1),
 "J3": ("Connector_Generic:Conn_01x04","I2C","Connector_PinHeader_2.54mm:PinHeader_1x04_P2.54mm_Vertical",1),
 "RV1":("Device:R_Potentiometer","20k", FP_POT,1),
 "RV2":("Device:R_Potentiometer","10k", FP_POT,1),
 "SW1":("Switch:SW_Push","Reset", FP_SW,1),
 "SW3":("Switch:SW_Push","CPC reset", FP_SW,1),
 "SW4":("Switch:SW_Push","BOOTSEL", FP_SW,1),
 "SW2":("Switch:SW_DIP_x02","DIP x2","Button_Switch_THT:SW_DIP_SPSTx02_Slide_9.78x6.7mm_W7.62mm_P2.54mm",1),
 "D1": ("Device:D_Schottky","1N5817","Diode_THT:D_DO-41_SOD81_P10.16mm_Horizontal",1),
 "D2": ("Device:D","1N4148","Diode_THT:D_DO-35_SOD27_P7.62mm_Horizontal",1),
}
RVALS = {"R1":"1k","R2":"1k","R3":"2k2","R14":"220R","R15":"220R",
         "R16":"100R","R17":"100R","R18":"4k7","R19":"220R","R20":"1k"}
for i in range(4,14): RVALS[f"R{i}"] = "330R"
CVALS = {"C1":"10n","C2":"10n","C3":"10u","C9":"10u","C11":"47u","C12":"100n"}
for r in ("C4","C5","C6","C7","C8","C10"): CVALS[r] = "100n"

for r,v in RVALS.items(): PARTS[r] = ("Device:R", v, FP_R, 1)
for r,v in CVALS.items():
    pol = v.endswith("u")
    PARTS[r] = ("Device:C_Polarized" if pol else "Device:C", v,
                FP_CP if pol else FP_C, 1)

# pin -> net, from the netlist
PINNET = {}
for net, nodes in by_net.items():
    for n in nodes:
        PINNET[n] = net

def rot(px, py, r):
    if r == 0:   return  px,  py
    if r == 90:  return -py,  px
    if r == 180: return -px, -py
    return                py, -px

def extent(lid):
    """Bounding box of a symbol's pins, which is what has to not overlap."""
    p = symlib.pins(lid)
    if not p: return 10.0, 10.0
    xs = [x for _,_,x,_,_ in p]; ys = [y for _,_,_,y,_ in p]
    return max(xs)-min(xs), max(ys)-min(ys)

# Grouped by what a reader would look for together. The placer stacks each
# group into columns, sized from the symbols rather than guessed -- the first
# attempt used a flat 30 mm pitch and A1, at 68.6 mm tall, overlapped its
# neighbours so thoroughly that every pin shorted into one net.
GROUPS = [
 ("CPC bus",   ["J1"]),
 ("Buffers",   ["U1","U2","U3","U4","U5"]),
 ("Module",    ["A1"]),
 ("Audio",     ["R1","C1","R2","C2","SW2","C3","RV1","R16","R17","J9",
                "R18","RV2"]),
 ("MIDI",      ["OK1","D2","R19","R20","R14","R15","J6","J7"]),
 ("Headers",   ["J2","J3","J10","SW1","SW3","SW4","C12"]),
 ("LED bar",   ["DS1"] + [f"R{i}" for i in range(4,14)]),
 ("Power",     ["D1","C9","C11","R3","C4","C5","C6","C7","C8","C10"]),
]

def place():
    """Stack each group into a column, wrapping when the page runs out."""
    PAGE_H, TOP, GAP, COL_GAP = 560.0, 30.0, 12.0, 0.0
    out, x = {}, 25.0
    for _name, refs in GROUPS:
        y, colw = TOP, 0.0
        for r in refs:
            w, h = extent(PARTS[r][0])
            if y + h > PAGE_H:                 # next column within the group
                x += colw + 24.0; y, colw = TOP, 0.0
            # Snap to the 1.27 mm grid. Without this the symbol was written
            # at full precision and the label rounded to two decimals, so
            # they missed each other by five microns and nothing connected.
            cx, cy = x + w/2, y + h/2
            out[r] = (round(cx/1.27)*1.27, round(cy/1.27)*1.27)
            y += h + GAP
            colw = max(colw, w)
        x += colw + 34.0                       # gap between groups
    return out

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
         '\t(generator_version "10.0")', f'\t(uuid "{U()}")', '\t(paper "A2")',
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
        for unit in range(1, units+1):
            ux = sx + (unit-1)*18
            L += [f'\t(symbol', f'\t\t(lib_id "{lid}")', f'\t\t(at {ux:.2f} {sy:.2f} 0)',
                  f'\t\t(unit {unit})', '\t\t(body_style 1)',
                  '\t\t(exclude_from_sim no) (in_bom yes) (on_board yes)',
                  '\t\t(in_pos_files yes) (dnp no)', f'\t\t(uuid "{U()}")',
                  f'\t\t(property "Reference" "{ref}" (at {ux:.2f} {sy-7.62:.2f} 0)'
                  ' (effects (font (size 1.27 1.27))))',
                  f'\t\t(property "Value" "{val}" (at {ux:.2f} {sy+7.62:.2f} 0)'
                  ' (effects (font (size 1.27 1.27))))',
                  f'\t\t(property "Footprint" "{fp}" (at {ux:.2f} {sy:.2f} 0)'
                  ' (hide yes) (effects (font (size 1.27 1.27))))']
            for num,_,_,_,_ in pins:
                L.append(f'\t\t(pin "{num}" (uuid "{U()}"))')
            L += ['\t\t(instances', f'\t\t\t(project "{PROJECT}"',
                  f'\t\t\t\t(path "/{{ROOT}}" (reference "{ref}") (unit {unit}))',
                  '\t\t\t)', '\t\t)', '\t)']

    nolabel, nc = [], []
    for ref,(lid, val, fp, units) in sorted(PARTS.items()):
        if ref not in pos: continue
        for unit, num, pname, px, py, prot in symlib.unit_pins(lid):
            sx, sy = pos[ref]
            sx += (unit-1)*18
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
            L += [f'\t(global_label "{net}"', '\t\t(shape bidirectional)',
                  f'\t\t(at {lx:.2f} {ly:.2f} 0)',
                  '\t\t(effects (font (size 1.27 1.27)) (justify left))',
                  f'\t\t(uuid "{U()}")', '\t)']
    for x, y in nc:
        L += [f'\t(no_connect (at {x:.2f} {y:.2f}) (uuid "{U()}"))']
    L.append(')')
    out = "\n".join(L).replace("{ROOT}", "00000000-0000-0000-0000-000000000000")
    open(sys.argv[1] if len(sys.argv)>1 else "lambdaspeak4.kicad_sch","w").write(out)
    print(f"placed {len(pos)} of {len(PARTS)} parts", file=sys.stderr)
    if missing: print(f"NOT PLACED: {missing}", file=sys.stderr)
    print(f"{len(nolabel)} pins with no net", file=sys.stderr)
    if nolabel[:12]: print("  e.g.", nolabel[:12], file=sys.stderr)

if __name__ == "__main__":
    main()
