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

/*  THE IMAGE IS PART OF THE FIXTURE, and that is easy to forget.
 *
 *  A trace records what the real controller returned from the disc that was
 *  in the drive, so the sector payloads only replay against that exact
 *  image. The traces used to be pointed at `disk/lambdaspeak-ai.dsk`, on the
 *  reasoning that they were taken from it and nothing needed committing --
 *  but the demo disk is rebuilt whenever a .BAS changes, and on 2026-11-03
 *  two comment lines in PCSPO.BAS moved every file after it. The test then
 *  reported 824 data-byte failures, which reads as a broken controller and
 *  is nothing of the kind.
 *
 *  So `emu/traces/fixture.dsk` is the disk as it was when the traces were
 *  captured, committed and never rebuilt, and this checks for it. A sum
 *  rather than a hash because it only has to catch a different disk, not
 *  resist one.  */
#define FIXTURE_SUM 0x0137A87Du

static uint32_t sum32(const uint8_t *b, uint32_t n)
{
    uint32_t s = 0, i;
    for (i = 0; i < n; i++) s += b[i];
    return s;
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
    if (sum32(img, len) != FIXTURE_SUM) {
        printf("  %s is not the image these traces were taken from\n"
               "  (sum %08X, expected %08X) -- the sector payloads cannot\n"
               "  match, and the failures below are the DISK differing, not\n"
               "  the controller. Use emu/traces/fixture.dsk.\n",
               imgpath, sum32(img, len), FIXTURE_SUM);
    }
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

/*  The error paths, measured off MAME's controller the same way the happy
 *  path was -- by driving it directly and writing down what came back. None
 *  of them appears in the replay traces, because a working disc ROM never
 *  provokes them, so without this they would be whatever I guessed. Two of
 *  them were not what I guessed. */
static void one(upd765_t *u, const char *name, const uint8_t *cmd, unsigned nc,
                const uint8_t *want, unsigned nw)
{
    uint8_t got[8];
    unsigned i, guard = 0;

    for (i = 0; i < nc; i++) upd765_write(u, cmd[i]);
    /*  Drain any execution phase the command entered. */
    while ((upd765_msr(u) & MSR_EXM) && guard++ < 100000) upd765_read(u);
    for (i = 0; i < nw && i < sizeof got; i++) got[i] = upd765_read(u);

    checks++;
    if (memcmp(got, want, nw)) {
        fails++;
        printf("  %-42s got ", name);
        for (i = 0; i < nw; i++) printf("%02X ", got[i]);
        printf("  expected ");
        for (i = 0; i < nw; i++) printf("%02X ", want[i]);
        printf("\n");
    } else {
        printf("  %-42s %s\n", name, "as the real controller");
    }
}

static void errors(const char *imgpath)
{
    static const uint8_t rd_absent[] = {0x66,0x00,0x00,0x00,0xFF,0x02,0xFF,0x2A,0xFF};
    static const uint8_t rd_wrongcyl[]={0x66,0x00,0x05,0x00,0xC1,0x02,0xC1,0x2A,0xFF};
    static const uint8_t wr_absent[] = {0x45,0x00,0x00,0x00,0xFF,0x02,0xFF,0x2A,0xFF};
    static const uint8_t sense_drv[] = {0x04,0x00};
    static const uint8_t invalid[]   = {0x1F};
    static const uint8_t recal[]     = {0x07,0x00};
    static const uint8_t senseint[]  = {0x08};
    static const uint8_t readid[]    = {0x4A,0x00};
    dsk_t d; upd765_t u; uint32_t len;
    uint8_t *img = slurp(imgpath, &len);

    if (!img || dsk_open(&d, img, len) != DSK_OK) { printf("  no image\n"); fails++; return; }

    puts("\nerror paths, against the values a real controller gave:");
    upd765_reset(&u, &d, 1);
    one(&u, "READ DATA, sector FF not on the track",
        rd_absent, 9, (const uint8_t[]){0x40,0x04,0x00,0x00,0x00,0xFF,0x02}, 7);
    one(&u, "READ DATA, wrong cylinder (ST2 = WC)",
        rd_wrongcyl, 9, (const uint8_t[]){0x40,0x04,0x10,0x05,0x00,0xC1,0x02}, 7);
    one(&u, "WRITE DATA, sector FF (ST1 = MA, not ND)",
        wr_absent, 9, (const uint8_t[]){0x40,0x01,0x00,0x00,0x00,0xFF,0x02}, 7);
    one(&u, "SENSE DRIVE STATUS, ready at track 0",
        sense_drv, 2, (const uint8_t[]){0x30}, 1);
    one(&u, "an invalid command",
        invalid, 1, (const uint8_t[]){0x80}, 1);

    /*  And with no disc at all, which is a different answer from a disc that
     *  simply lacks the sector: Not Ready rather than No Data. */
    upd765_reset(&u, 0, 1);
    one(&u, "RECALIBRATE with no disc, then SENSE INT",
        recal, 2, (const uint8_t[]){0}, 0);
    one(&u, "   ... SENSE INT reports SE|NR",
        senseint, 1, (const uint8_t[]){0x28,0x00}, 2);
    one(&u, "READ ID with no disc reports IC|NR",
        readid, 2, (const uint8_t[]){0x48,0x00,0x00,0x00,0x00,0x00,0x00}, 7);
    free(img);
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
    errors(argv[1]);
    printf("\n%u comparisons, %u failures -- %s\n",
           checks, fails, fails ? "*** FAILED ***" : "every byte agreed");
    return fails ? 1 : 0;
}
