#!/usr/bin/env python3
"""Diff KiCad's exported netlist against netlist.py.

This is the check the whole schematic-generation exercise exists for: the
schematic is only trustworthy if what KiCad reads out of it matches what was
intended, node for node.
"""
import os, re, sys
from netlist import by_net

def kicad_nets(path):
    """Walk the (nets ...) block by balancing parentheses.

    An earlier version used a regex with a lookahead for the next net, which
    silently never matched -- so the first net absorbed the whole file and
    every pin appeared to be shorted together. The schematic was fine; the
    checker was not. A checker that fails this way is worse than none, so
    this one counts brackets.
    """
    s = open(path).read()
    i = s.index("(nets")
    out, depth, j = {}, 0, i
    starts = []
    while j < len(s):
        c = s[j]
        if c == '"':
            j += 1
            while s[j] != '"' or s[j-1] == '\\': j += 1
        elif c == '(':
            if s.startswith("(net", j) and not s.startswith("(nets", j):
                starts.append(j)
            depth += 1
        elif c == ')':
            depth -= 1
            if starts and depth == len(starts) + 0:
                pass
            if depth == 0: break
        j += 1
    for st in starts:
        d, k = 0, st
        while k < len(s):
            if s[k] == '"':
                k += 1
                while s[k] != '"' or s[k-1] == '\\': k += 1
            elif s[k] == '(': d += 1
            elif s[k] == ')':
                d -= 1
                if d == 0: break
            k += 1
        blk = s[st:k+1]
        nm = re.search(r'\(name "([^"]*)"\)', blk)
        if not nm: continue
        nodes = re.findall(r'\(ref "([^"]*)"\)\s*\(pin "([^"]*)"\)', blk)
        out[nm.group(1).lstrip('/')] = {f"{r}.{p}" for r, p in nodes}
    return out

def norm(nodes):
    return frozenset(nodes)

def main(path):
    k = kicad_nets(path)
    mine = {n: {x for x in v} for n, v in by_net.items()}

    # KiCad renames pins to numbers; ours are a mix, so compare by SET SHAPE:
    # two nets match if they contain the same (ref, pin-or-name) once mapped.
    import symlib, gen_sch
    # A part may repeat a pin name -- the module has six grounds -- so a
    # name maps to a SET of numbers, and all of them belong to the net.
    alias = {}
    for ref,(lid,_,_,_) in gen_sch.PARTS.items():
        for num, pname, *_ in symlib.pins(lid):
            for key in {pname, pname.lstrip('~{').rstrip('}')}:
                alias.setdefault(f"{ref}.{key}", set()).add(f"{ref}.{num}")
    def expand(v):
        out = set()
        for x in v: out |= alias.get(x, {x})
        return out
    mine = {n: expand(v) for n, v in mine.items()}

    # A net with one node -- GP45 and GP47, spare GPIO brought out to a label
    # so the board can be jumpered later -- is not a connection, and KiCad
    # does not export it as one. Drop them from both sides rather than
    # reporting them as missing every run.
    kk   = {n: v for n, v in k.items() if len(v) > 1}
    mine = {n: v for n, v in mine.items() if len(v) > 1}
    names_only_mine = set(mine) - set(kk)
    names_only_k    = set(kk) - set(mine)

    bad = 0
    print(f"netlist.py: {len(mine)} nets     KiCad: {len(kk)} multi-pin nets\n")
    for n in sorted(set(mine) & set(kk)):
        if mine[n] != kk[n]:
            bad += 1
            print(f"  MISMATCH {n}")
            if mine[n]-kk[n]: print(f"     only in netlist.py: {sorted(mine[n]-kk[n])}")
            if kk[n]-mine[n]: print(f"     only in KiCad     : {sorted(kk[n]-mine[n])}")
    if names_only_mine: print(f"\n  nets missing from the schematic: {sorted(names_only_mine)}")
    if names_only_k:    print(f"\n  nets only in the schematic    : {sorted(names_only_k)}")
    ok = not bad and not names_only_mine and not names_only_k
    print(f"\n{'MATCH -- every net agrees' if ok else f'{bad} mismatched nets'}")
    return 0 if ok else 1

# Default to the netlist exported beside the project. It used to be a path
# under /tmp, which outlived several schematic changes and reported fourteen
# mismatches that were all the checker reading a stale file.
HERE = os.path.dirname(os.path.abspath(__file__))
sys.exit(main(sys.argv[1] if len(sys.argv) > 1
              else os.path.join(HERE, "lambdaspeak4.net")))
