/*  Does upd765.c answer what a real controller answered?  GPL-3.
 *
 *      ./upd765_test <image.dsk> <trace.txt> ...
 *
 *  The traces are what AMSDOS and Parados actually got out of MAME's uPD765,
 *  captured by emu/fdctrace.lua: one line per access to &FB7F, as
 *
 *      W 66 80     the CPU wrote 66 while the MSR read 80
 *      R 40 D0     the CPU read 40 while the MSR read D0
 *
 *  So the test is not "does it look right". Every write in the trace is
 *  replayed into the emulation, every read is compared against what the real
 *  part returned, and every MSR is compared against what the real part was
 *  presenting at that instant. A disagreement anywhere is a failure.
 *
 *  Execution-phase bytes are the one exception: those are sector data, and
 *  they come from whichever disc was in the drive when the trace was taken.
 *  They are counted and their length checked, but their values are only
 *  compared when the same image is supplied.
 *
 *  READ ID's record byte is the other, and for a better reason. A real
 *  controller answers it with whichever sector header is passing under the
 *  head at that instant, so the answer is a function of ROTATION and not of
 *  the disc: AMSDOS was told C8 and Parados C3 for the same track of the same
 *  image. An emulation with no platter cannot reproduce a particular one and
 *  should not pretend to. So that byte is checked against something stronger
 *  than the trace -- it must be a sector that genuinely exists on the track
 *  the head is on. Equality there would be testing MAME's flywheel.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "upd765.h"

static int fails, checks;

static void bad(const char *what, unsigned line, unsigned exp, unsigned got)
{
    if (fails < 12)
        printf("  line %-6u %-26s expected %02X, got %02X\n",
               line, what, exp, got);
    fails++;
}

static uint8_t *slurp(const char *p, uint32_t *len)
{
    FILE *f = fopen(p, "rb");
    uint8_t *b; long n;
    if (!f) return 0;
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    b = malloc((size_t)n);
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = 0; }
    fclose(f); *len = (uint32_t)n; return b;
}

static int replay(const char *imgpath, const char *tracepath, int same_image)
{
    dsk_t    d;
    upd765_t u;
    uint32_t len;
    uint8_t *img = slurp(imgpath, &len);
    FILE *f;
    char line[64];
    unsigned ln = 0, cmds = 0, datab = 0, before = fails, rotational = 0;
    unsigned last_cmd = 0, res_i = 0;

    if (!img) { printf("  cannot read %s\n", imgpath); return 1; }
    if (dsk_open(&d, img, len) != DSK_OK) { printf("  bad image\n"); free(img); return 1; }
    upd765_reset(&u, &d, 1);

    f = fopen(tracepath, "r");
    if (!f) { printf("  cannot read %s\n", tracepath); free(img); return 1; }

    while (fgets(line, sizeof line, f)) {
        char dir; unsigned byte, msr;
        ln++;
        if (sscanf(line, "%c %x %x", &dir, &byte, &msr) != 3) continue;
        if (dir == 'M') { upd765_motor(&u, (uint8_t)byte); continue; }

        /*  The MSR is checked at every single access, which is the part that
         *  catches a state machine drifting out of phase -- a wrong result
         *  byte is obvious, a wrong MSR is what makes a real CPC hang in a
         *  polling loop forever. */
        checks++;
        if (upd765_msr(&u) != (uint8_t)msr)
            bad("MSR", ln, msr, upd765_msr(&u));

        if (dir == 'W') {
            if (msr & MSR_EXM) datab++;
            else {
                cmds++;
                /*  A command byte is one written while the controller is
                 *  idle; remember which, so the result bytes can be read in
                 *  context. */
                if (upd765_msr(&u) == MSR_RQM) { last_cmd = byte & 0x1Fu; res_i = 0; }
            }
            upd765_write(&u, (uint8_t)byte);
        } else {
            uint8_t got = upd765_read(&u);
            checks++;
            if (msr & MSR_EXM) {
                datab++;
                if (same_image && got != (uint8_t)byte)
                    bad("sector data", ln, byte, got);
            } else {
                /*  Result byte 5 of a READ ID is the record number, and it
                 *  is whatever was passing the head. Check it is real rather
                 *  than checking it is the same. */
                if (last_cmd == 0x0Au && res_i == 5) {
                    dsk_track_t t;
                    rotational++;
                    if (dsk_track(&d, u.pcn, 0, &t) != DSK_OK || !dsk_find(&t, got))
                        bad("READ ID gave a sector not on the track", ln, byte, got);
                } else if (got != (uint8_t)byte) {
                    bad("result byte", ln, byte, got);
                }
                res_i++;
            }
        }
    }
    fclose(f);
    free(img);
    printf("  %-24s %5u lines, %4u cmd/result, %5u data, %u rotational -- %s\n",
           strrchr(tracepath, '/') ? strrchr(tracepath, '/') + 1 : tracepath,
           ln, cmds, datab, rotational, fails == before ? "match" : "MISMATCH");
    return fails != before;
}

int main(int argc, char **argv)
{
    int i;
    if (argc < 3 || (argc & 1) == 0) {
        puts("usage: upd765_test <image.dsk> <trace.txt> [<image> <trace> ...]");
        return 2;
    }
    puts("replaying real controller traces into upd765.c:");
    for (i = 1; i + 1 < argc; i += 2) replay(argv[i], argv[i + 1], 1);
    printf("\n%u comparisons, %u failures -- %s\n",
           checks, fails, fails ? "*** FAILED ***" : "every byte agreed");
    return fails ? 1 : 0;
}
