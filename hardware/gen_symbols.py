#!/usr/bin/env python3
"""Build lib/ls4.kicad_sym: the symbols this project derives for itself.

Three of the four buffers have DIR strapped to +3V3, so their A pins are
inputs and their B pins are outputs, full stop. KiCad's stock 74LS245 calls
every one of them tri-state, which is right for U1 -- whose DIR is driven by
GP27 -- and wrong for the rest. It also means that tying U4's three spare A
inputs to ground, which is what you must do with a CMOS input you are not
using, reads to ERC as a tri-state pin shorted to a power rail.

Saying what the part actually does here fixes the warning at its cause
rather than silencing it.
"""
import re, sys, symlib

NAME = "74LVC245_A2B"

def build_245():
    d = symlib.definition("74xx:74LS245")
    d = re.sub(r'^\t+', '', d, flags=re.M)

    def retype(m):
        etype, rest, name = m.group(1), m.group(2), m.group(3)
        if   re.fullmatch(r'A\d', name): etype = "input"
        elif re.fullmatch(r'B\d', name): etype = "output"
        return f'(pin {etype}{rest}(name "{name}"'
    d, n = re.subn(r'\(pin (\w+)(\s+\w+\s*\(at[^)]*\)\s*\(length [\d.]+\)\s*)'
                   r'\(name "([^"]+)"', retype, d)
    assert n == 20, f"{n} pins rewritten, expected 20"

    d = d.replace('(symbol "74xx:74LS245"', f'(symbol "{NAME}"', 1)
    d = d.replace('(symbol "74LS245_1_0"', f'(symbol "{NAME}_1_0"', 1)
    d = d.replace('(symbol "74LS245_1_1"', f'(symbol "{NAME}_1_1"', 1)
    d = d.replace('"74LS245"', '"74LVC245"')          # the value field
    return "\n".join("\t" + l if l.strip() else l for l in d.split("\n"))

def flatten(lib_id, new_name):
    """Copy a derived symbol into this project's library, standing alone.

    `MCP6002-xP` is `(extends "LM2904")`, so KiCad's own copy carries
    properties and no drawing. symlib.definition() flattens that, but a
    flattened copy no longer matches the library it came from and ERC says
    so. Keeping our own copy, under our own name, is both honest and quiet.
    """
    d = symlib.definition(lib_id)
    d = re.sub(r'^\t+', '', d, flags=re.M)
    old = lib_id.split(":")[1]
    d = d.replace(f'(symbol "{lib_id}"', f'(symbol "{new_name}"', 1)
    d = d.replace(f'(symbol "{old}_', f'(symbol "{new_name}_')
    d = d.replace(f'"{old}"', f'"{new_name}"')
    return "\n".join("\t" + l if l.strip() else l for l in d.split("\n"))

def library():
    parts = [build_245(), flatten("Amplifier_Operational:MCP6002-xP", "MCP6002")]
    return ('(kicad_symbol_lib\n\t(version 20241209)\n'
            '\t(generator "lambdaspeak4")\n' + "\n".join(parts) + "\n)\n")

if __name__ == "__main__":
    sys.stdout.write(library())
