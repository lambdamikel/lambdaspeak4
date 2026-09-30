#!/usr/bin/env python3
"""Read KiCad symbol libraries: pull out a symbol's definition and its pins.

KiCad 10 keeps stock libraries as .kicad_symdir directories of one file per
symbol; project libraries are still single .kicad_sym files. Both are
handled, as is `extends`, which is how 74HC245 inherits 74LS245's pins.
"""
import os, re, glob

STOCK = "/home/mike/.cache/kicad10/AppDir/share/kicad/symbols"
LOCAL = os.path.join(os.path.dirname(os.path.abspath(__file__)), "lib")

def _libfile(lib):
    d = os.path.join(STOCK, f"{lib}.kicad_symdir")
    if os.path.isdir(d): return d
    for cand in (os.path.join(LOCAL, f"{lib}.kicad_sym"),
                 os.path.join(STOCK, f"{lib}.kicad_sym")):
        if os.path.isfile(cand): return cand
    raise FileNotFoundError(lib)

def _blocks(text):
    """Split a library's text into {symbol name: its s-expression block}."""
    out = {}
    for m in re.finditer(r'\n\t\(symbol "([^"]+)"', text):
        name, start = m.group(1), m.start()+1
        depth, i = 0, start
        while i < len(text):
            if text[i] == '(': depth += 1
            elif text[i] == ')':
                depth -= 1
                if depth == 0: break
            elif text[i] == '"':
                i += 1
                while text[i] != '"' or text[i-1] == '\\': i += 1
            i += 1
        out[name] = text[start:i+1]
    return out

_cache = {}
def _lib(lib):
    if lib in _cache: return _cache[lib]
    p = _libfile(lib)
    blocks = {}
    if os.path.isdir(p):
        for f in glob.glob(os.path.join(p, "*.kicad_sym")):
            blocks.update(_blocks(open(f).read()))
    else:
        blocks.update(_blocks(open(p).read()))
    _cache[lib] = blocks
    return blocks

def _resolve(blocks, name):
    """Follow `extends` to the symbol that actually carries the drawing."""
    seen, blk = set(), blocks[name]
    while True:
        m = re.search(r'\(extends "([^"]+)"', blk)
        if not m or m.group(1) in seen: break
        seen.add(m.group(1)); blk = blocks[m.group(1)]
    return blk

def definition(lib_id):
    """The symbol block, with the library prefix in its name as a .kicad_sch
       lib_symbols entry needs.

    A derived symbol -- `MCP6002-xP` is `(extends "LM2904")` -- carries
    properties and nothing else: no graphics, no pins. A schematic's
    lib_symbols has to be self-contained, so copying the derived block
    verbatim produced a symbol with no pins at all. KiCad reported it as an
    annotation error and every one of U6's connections silently vanished.
    Flatten it: take the parent's body, keep the child's properties and
    name.
    """
    lib, name = lib_id.split(":")
    blocks = _lib(lib)
    blk = blocks[name]
    if re.search(r'\(extends "', blk):
        parent = _resolve(blocks, name)
        # the child's own properties override the parent's of the same name
        child_props = dict(re.findall(r'(\(property "([^"]+)")', blk))
        body = re.sub(r'\n\t\t\(property "([^"]+)".*?(?=\n\t\t\(\w)', '', parent,
                      flags=re.S)
        props = "".join(m.group(0) for m in
                        re.finditer(r'\n\t\t\(property "[^"]+".*?(?=\n\t\t\(\w)',
                                    blk, re.S))
        head, rest = body.split("\n", 1)
        blk = head + props + "\n" + rest
        # the parent's unit sub-symbols are named after the parent; KiCad
        # requires them to be named after the symbol they sit in.
        pname = re.match(r'\s*\(symbol "([^"]+)"', parent).group(1)
        blk = blk.replace(f'(symbol "{pname}_', f'(symbol "{name}_')
    return re.sub(r'^\t\(symbol "[^"]+"', f'\t\t(symbol "{lib}:{name}"', blk, count=1)

def pins(lib_id):
    """[(number, name, x, y, rotation)] in symbol coordinates (Y up)."""
    lib, name = lib_id.split(":")
    blocks = _lib(lib)
    seen, blk = set(), blocks[name]
    while True:                                  # follow `extends`
        m = re.search(r'\(extends "([^"]+)"', blk)
        if not m or m.group(1) in seen: break
        seen.add(m.group(1)); blk = blocks[m.group(1)]
    out = []
    for pm in re.finditer(
            r'\(pin\s+\S+\s+\S+\s*\(at\s+([-\d.]+)\s+([-\d.]+)\s+([-\d.]+)\).*?'
            r'\(name\s+"([^"]*)".*?\(number\s+"([^"]*)"', blk, re.S):
        x, y, rot, nm, num = pm.groups()
        out.append((num, nm, float(x), float(y), float(rot)))
    return out

def unit_pins(lib_id):
    """[(unit, number, name, x, y, rot)] -- which unit each pin belongs to.

    A multi-unit part such as the 74LS32 places one symbol per gate plus one
    for power, and a label may only be attached to a pin that unit actually
    draws. Labelling every pin on every unit puts power pins at a gate's
    coordinates, where nothing connects."""
    lib, name = lib_id.split(":")
    blocks = _lib(lib)
    seen, blk = set(), blocks[name]
    while True:
        m = re.search(r'\(extends "([^"]+)"', blk)
        if not m or m.group(1) in seen: break
        seen.add(m.group(1)); blk = blocks[m.group(1)]
    base = re.match(r'\s*\(symbol "([^"]+)"', blk).group(1)
    out = []
    for um in re.finditer(r'\(symbol "%s_(\d+)_\d+"' % re.escape(base), blk):
        unit = int(um.group(1))
        start = um.start()
        d, k = 0, start
        while k < len(blk):
            if blk[k] == '(': d += 1
            elif blk[k] == ')':
                d -= 1
                if d == 0: break
            k += 1
        for pm in re.finditer(
                r'\(pin\s+\S+\s+\S+\s*\(at\s+([-\d.]+)\s+([-\d.]+)\s+([-\d.]+)\).*?'
                r'\(name\s+"([^"]*)".*?\(number\s+"([^"]*)"', blk[start:k], re.S):
            x, y, rot, nm, num = pm.groups()
            # unit 0 is the shared graphical unit, not a real one: its
            # pins belong to unit 1. Treating it as unit 0 offset every
            # label on those symbols by one column to the left.
            out.append((max(unit,1), num, nm, float(x), float(y), float(rot)))
    if not out:                       # single-unit symbol
        out = [(1,) + p for p in pins(lib_id)]
    return out


if __name__ == "__main__":
    for lid in ("74xx:74LS245", "74xx:74LS32", "Device:R", "Isolator:6N138",
                "cpc:CPC_EXPANSION_PORT", "core2350b:Core2350B",
                "bargraph:LED_Bargraph_10", "Connector:DIN-5_180degree",
                "Switch:SW_Push", "Switch:SW_DIP_x02", "Device:R_Potentiometer",
                "Device:C", "Device:C_Polarized", "Device:D"):
        try:
            p = pins(lid)
            print(f"  {lid:34s} {len(p):3d} pins")
        except Exception as e:
            print(f"  {lid:34s} FAILED: {type(e).__name__} {e}")
