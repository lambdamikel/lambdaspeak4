/*  Does the controller read every sector of every disc shape?  GPL-3.
 *
 *  Not just the 40-track single-sided DATA disc the traces were taken on.
 *  CPC discs come 40 and 42 tracks, and 80 tracks single or double sided --
 *  Parados reads those -- and nothing else here exercises a cylinder past
 *  41 or the second head. So this builds a CPCEMU image of each shape in
 *  memory, every sector holding bytes that say where they are, and drives the
 *  card's own upd765.c through all of them: SEEK to the cylinder, SENSE
 *  INTERRUPT, then READ DATA for each sector, checking the bytes and the
 *  result. Built in memory so it needs no third-party image to run.
 *
 *  First run 2026-11-03, by hand, on a real 80x2 image (1440 sectors): clean.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "upd765.h"
#include "dsk.h"

#define NSEC 9
#define SECB 512

static upd765_t u;

static void cmd(const uint8_t *b, int n) { for (int i = 0; i < n; i++) upd765_write(&u, b[i]); }
static int results(uint8_t *r)
{
    int n = 0;
    while ((upd765_msr(&u) & 0x10) && n < 16) r[n++] = upd765_read(&u);
    return n;
}

static uint8_t mark(unsigned c, unsigned h, unsigned s, unsigned i)
{
    return (uint8_t)(c * 7u + h * 131u + s * 29u + i);
}

/*  A standard CPCEMU image: a 256-byte disc header, then per track a 256-byte
 *  track header and NSEC sectors of SECB bytes, IDs C1..C9. */
static uint8_t *build(unsigned tracks, unsigned sides, uint32_t *len)
{
    const unsigned tsize = 256 + NSEC * SECB;
    *len = 256 + tracks * sides * tsize;
    uint8_t *img = calloc(1, *len);
    memcpy(img, "MV - CPCEMU Disk-File\r\nDisk-Info\r\n", 34);
    img[0x30] = (uint8_t)tracks; img[0x31] = (uint8_t)sides;
    img[0x32] = (uint8_t)(tsize & 0xFF); img[0x33] = (uint8_t)(tsize >> 8);
    for (unsigned c = 0; c < tracks; c++) for (unsigned h = 0; h < sides; h++) {
        uint8_t *t = img + 256 + (c * sides + h) * tsize;
        memcpy(t, "Track-Info\r\n", 12);
        t[0x10] = (uint8_t)c; t[0x11] = (uint8_t)h;
        t[0x14] = 2; t[0x15] = NSEC; t[0x16] = 0x4E; t[0x17] = 0xE5;
        for (unsigned s = 0; s < NSEC; s++) {
            uint8_t *si = t + 0x18 + 8 * s;
            si[0] = (uint8_t)c; si[1] = (uint8_t)h; si[2] = (uint8_t)(0xC1 + s); si[3] = 2;
            for (unsigned i = 0; i < SECB; i++) t[256 + s * SECB + i] = mark(c, h, s, i);
        }
    }
    return img;
}

static int run(unsigned tracks, unsigned sides)
{
    uint32_t len; uint8_t *img = build(tracks, sides, &len);
    dsk_t d; int bad = 0; unsigned secs = 0;
    if (dsk_open(&d, img, len) != DSK_OK) { printf("  %2ux%u: dsk_open refused it\n", tracks, sides); free(img); return 1; }
    upd765_reset(&u, &d, 1);
    for (unsigned c = 0; c < tracks; c++) for (unsigned h = 0; h < sides; h++) {
        uint8_t r[16], seek[3] = {0x0F, (uint8_t)(h << 2), (uint8_t)c}, si = 0x08;
        cmd(seek, 3); cmd(&si, 1); results(r);
        if (r[1] != c) { bad++; continue; }
        for (unsigned s = 0; s < NSEC; s++) {
            uint8_t rd[9] = {0x46, (uint8_t)(h << 2), (uint8_t)c, (uint8_t)h,
                             (uint8_t)(0xC1 + s), 2, (uint8_t)(0xC1 + s), 0x2A, 0xFF};
            cmd(rd, 9);
            unsigned got = 0, wrong = 0;
            while ((upd765_msr(&u) & 0xF0) == 0xF0 && got < 4 * SECB) {
                if (upd765_read(&u) != mark(c, h, s, got)) wrong++;
                got++;
            }
            const int n = results(r);
            if (got != SECB || wrong || n != 7 || (r[0] & 0xC0) != 0x40 || r[2]
                || r[3] != c || r[4] != h || r[5] != 0xC1 + s) bad++;
            secs++;
        }
    }
    printf("  %2u tracks x %u side%s  %4u sectors  %s\n", tracks, sides, sides > 1 ? "s" : " ",
           secs, bad ? "*** WRONG ***" : "ok");
    free(img);
    return bad != 0;
}

int main(void)
{
    int bad = 0;
    puts("every sector of every disc shape, through the card's controller:");
    bad += run(40, 1);
    bad += run(42, 1);
    bad += run(80, 1);
    bad += run(80, 2);
    printf("%s\n", bad ? "*** FAILED ***" : "all shapes read");
    return bad != 0;
}
