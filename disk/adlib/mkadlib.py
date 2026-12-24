#!/usr/bin/env python3
"""Build the AdLib test disc: ../lambdaspeak-adlib.dsk.  LambdaSpeak 4, GPL-3.

    python3 disk/adlib/mkadlib.py            needs rasm (or RASM=) and a C compiler

  OPL.BAS     the chip from BASIC, with OUT alone
  CANON.BAS   plays CANON.OPL with OPLAY.BIN
  CANON.OPL   the console's tune ('OPT'), recorded from sp0256/src/opl_demo.c, so
              card and disc play the same writes
  OPLAY.BIN   oplay.asm, the player; the stream's format is described there
"""
import os, shutil, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(os.path.dirname(HERE))
SRC = os.path.join(ROOT, 'sp0256/src')
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import amsdos

RECORDER = r"""
#include <stdio.h>
#include "opl_demo.h"
static int sel[2], n; static uint32_t start = 0; static unsigned long at = 0;
static struct { unsigned char r, v; } w[2][255]; static int c[2]; static uint32_t t_ev;
static void flush(void) {
    if (!(c[0] | c[1])) return;
    unsigned long tick = (t_ev - start) * 3ul / 10000ul, d = tick - at; at = tick;
    while (d > 254) { putchar(254); putchar(0); putchar(0); d -= 254; }
    putchar((int)d);
    for (int b = 0; b < 2; b++) { putchar(c[b]); for (int i = 0; i < c[b]; i++) { putchar(w[b][i].r); putchar(w[b][i].v); } c[b] = 0; }
}
void opl_bus_reset(uint32_t t) { (void)t; }
void opl_bus_write(uint16_t a, uint8_t d, uint32_t t) {
    int b = a >> 1 & 1; if (!(a & 1)) { sel[b] = d; return; }
    /* order between the banks is lost inside an event: the OPL3 switch goes alone, first */
    if (t != t_ev || c[b] == 255) flush();
    t_ev = t; w[b][c[b]].r = (unsigned char)sel[b]; w[b][c[b]++].v = d; n++;
    if (b && (sel[1] == 5 || sel[1] == 4)) flush();
}
int main(void) { uint32_t t = 0; opl_demo_start(t); while (opl_demo_tick(t)) t += 1000; flush();
    /* The last chord is held by time alone, no write marks its end: without this the player let go of it at once. */
    for (unsigned long d = (t - start) * 3ul / 10000ul - at; d; ) { unsigned long k = d > 254 ? 254 : d; putchar((int)k); putchar(0); putchar(0); d -= k; }
    putchar(255); fprintf(stderr, "%d register writes\n", n); }
"""

def main():
    rasm = os.environ.get('RASM') or shutil.which('rasm') or os.path.expanduser('~/claude/midi80/toolchain/rasm/rasm')
    with tempfile.TemporaryDirectory() as t:
        c = os.path.join(t, 'rec.c'); open(c, 'w').write(RECORDER)
        subprocess.run([os.environ.get('CC', 'cc'), '-O1', '-I', SRC, c, os.path.join(SRC, 'opl_demo.c'), '-o', t + '/rec'], check=True)
        song = subprocess.run([t + '/rec'], check=True, stdout=subprocess.PIPE).stdout
        subprocess.run([rasm, os.path.join(HERE, 'oplay.asm'), '-ob', t + '/oplay.bin'], check=True, stdout=subprocess.DEVNULL, cwd=t)
        play = open(t + '/oplay.bin', 'rb').read()
        assert len(play) <= 0x100, 'the player runs into the song at &2900'
        out = []
        for name, load, data in (('OPLAY.BIN', 0x2800, play), ('CANON.OPL', 0x2900, song)):
            p = os.path.join(HERE, name); out.append(p)
            open(p, 'wb').write(amsdos.header(name, load, len(data), load) + data)
        print(f'player {len(play)} bytes, song {len(song)}')
        subprocess.run([sys.executable, os.path.join(ROOT, 'tools/mkcpcdisk.py'), t + '/adlib',
                        os.path.join(HERE, 'OPL.BAS'), os.path.join(HERE, 'CANON.BAS')] + out, check=True)
        shutil.copy(t + '/adlib.dsk', os.path.join(ROOT, 'disk/lambdaspeak-adlib.dsk'))

if __name__ == '__main__':
    main()
