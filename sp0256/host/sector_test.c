/*  What a copy-protected disc asks of the controller.  GPL-3.
 *
 *  An extended .dsk keeps, per sector, the ST1/ST2 the dumper's controller
 *  reported, and protection checks read exactly those: a deliberate CRC error,
 *  a deleted mark, an id with no data behind it, or a weak sector stored as
 *  several copies that must not read the same twice. This builds one of each
 *  in memory and checks what upd765.c answers -- plus FORMAT TRACK, which
 *  could not be reached at all until param_count() learned it, and the head
 *  bit in ST0 on side 1.
 *
 *  2026-11-04, for Ballblazer, whose track 20 is sixteen sectors flagged with
 *  data CRC errors (ST1 = ST2 = &20).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "upd765.h"
#include "dsk.h"

static upd765_t u;
static int fails;

static void cmd(const uint8_t *b, int n) { for (int i = 0; i < n; i++) upd765_write(&u, b[i]); }
static int results(uint8_t *r)
{
    int n = 0;
    while ((upd765_msr(&u) & 0x10) && n < 16) r[n++] = upd765_read(&u);
    return n;
}
static void expect(const char *what, int ok)
{
    printf("  %-58s %s\n", what, ok ? "ok" : "FAILED");
    if (!ok) fails++;
}

/*  Read sectors R..EOT on the current cylinder; returns the data byte count
 *  and leaves the result in r. */
static int read_data(uint8_t hd, uint8_t c, uint8_t h, uint8_t r0, uint8_t eot,
                     uint8_t *buf, int cap, uint8_t *res)
{
    const uint8_t c_read[9] = { 0x46, hd, c, h, r0, 2, eot, 0x2A, 0xFF };
    int got = 0;
    cmd(c_read, 9);
    while ((upd765_msr(&u) & 0xF0) == 0xF0) {
        uint8_t v = upd765_read(&u);
        if (got < cap) buf[got] = v;
        got++;
    }
    results(res);
    return got;
}

/*  An extended image: one track a side, sectors described by the table. */
typedef struct { uint8_t r, n, st1, st2; uint16_t len; uint8_t fill, fill2; } sec_t;

static uint8_t *build_ext(const sec_t *s, int ns, unsigned sides, uint32_t *len_out)
{
    uint32_t tsize = 256;
    for (int i = 0; i < ns; i++) tsize += s[i].len;
    tsize = (tsize + 255u) & ~255u;
    uint32_t len = 256 + tsize * sides;
    uint8_t *img = calloc(1, len);
    memcpy(img, "EXTENDED CPC DSK File\r\nDisk-Info\r\n", 34);
    img[0x30] = 1; img[0x31] = (uint8_t)sides;
    for (unsigned h = 0; h < sides; h++) {
        img[0x34 + h] = (uint8_t)(tsize >> 8);
        uint8_t *t = img + 256 + h * tsize;
        memcpy(t, "Track-Info\r\n", 12);
        t[0x10] = 0; t[0x11] = (uint8_t)h; t[0x14] = 2; t[0x15] = (uint8_t)ns; t[0x16] = 0x4E; t[0x17] = 0xE5;
        uint8_t *d = t + 256;
        for (int i = 0; i < ns; i++) {
            uint8_t *e = t + 0x18 + i * 8;
            e[0] = 0; e[1] = 0; e[2] = s[i].r; e[3] = s[i].n; e[4] = s[i].st1; e[5] = s[i].st2;
            e[6] = (uint8_t)s[i].len; e[7] = (uint8_t)(s[i].len >> 8);
            for (int k = 0; k < s[i].len; k++)
                d[k] = (uint8_t)(k < 512 ? s[i].fill : s[i].fill2) ^ (uint8_t)h;
            d += s[i].len;
        }
    }
    *len_out = len;
    return img;
}

int main(void)
{
    static uint8_t buf[4096], res[16];
    dsk_t d;
    uint32_t len;

    /*  Side 1 ids say head 0, as on Batman Forever: only the HD bit picks the side. */
    const sec_t secs[] = {
        { 1, 2, 0x80, 0x00, 512,  0x11, 0 },   /* good -- the dumper's EN only   */
        { 2, 2, 0x20, 0x20, 512,  0x22, 0 },   /* data CRC error                 */
        { 3, 2, 0x00, 0x00, 1024, 0xAA, 0x55 },/* weak: two copies               */
        { 4, 2, 0x01, 0x01, 0,    0,    0 },   /* id, no data field              */
        { 5, 2, 0x00, 0x40, 512,  0x33, 0 },   /* deleted data mark              */
        { 6, 2, 0x00, 0x00, 512,  0x44, 0 },
    };
    uint8_t *img = build_ext(secs, 6, 2, &len);
    if (dsk_open(&d, img, len) != DSK_OK) { puts("image did not open"); return 1; }
    upd765_reset(&u, &d, 1);

    puts("sectors the dump marked, through the card's controller:");
    int n = read_data(0, 0, 0, 1, 1, buf, sizeof buf, res);
    expect("good sector: 512 bytes, 40 80 00 -- the dump's EN ignored",
           n == 512 && buf[0] == 0x11 && res[0] == 0x40 && res[1] == 0x80 && res[2] == 0);

    n = read_data(0, 0, 0, 2, 6, buf, sizeof buf, res);
    expect("CRC error: data handed over, then 40 20 20 on R=2",
           n == 512 && buf[0] == 0x22 && res[0] == 0x40 && res[1] == 0x20 && res[2] == 0x20 && res[5] == 2);

    n = read_data(0, 0, 0, 3, 3, buf, sizeof buf, res);
    uint8_t first = buf[0];
    int n2 = read_data(0, 0, 0, 3, 3, buf, sizeof buf, res);
    expect("weak sector: 512 bytes a read, the two copies in turn",
           n == 512 && n2 == 512 && first == 0xAA && buf[0] == 0x55);

    n = read_data(0, 0, 0, 4, 4, buf, sizeof buf, res);
    expect("no data field: no execution phase, 40 01 01",
           n == 0 && res[0] == 0x40 && res[1] == 0x01 && res[2] == 0x01);

    n = read_data(0, 0, 0, 5, 6, buf, sizeof buf, res);
    expect("deleted mark: data, then the command ends on it, CM set",
           n == 512 && buf[0] == 0x33 && res[0] == 0x40 && res[2] == 0x40 && res[5] == 5);

    n = read_data(0, 0, 0, 6, 6, buf, sizeof buf, res);
    expect("an ordinary sector after them: 40 80 00",
           n == 512 && buf[0] == 0x44 && res[0] == 0x40 && res[1] == 0x80);

    n = read_data(4, 0, 0, 1, 1, buf, sizeof buf, res);
    expect("side 1 (HD set, ids say head 0): its own bytes, ST0 = 44",
           n == 512 && buf[0] == (0x11 ^ 1) && res[0] == 0x44 && res[4] == 0);

    n = read_data(1, 0, 0, 1, 1, buf, sizeof buf, res);
    expect("drive B: answered from the one drive, ST0 = 41",
           n == 512 && res[0] == 0x41);
    free(img);

    /*  FORMAT TRACK on a plain 9 x 512 track: same geometry, new ids, filled. */
    puts("FORMAT TRACK:");
    {
        const sec_t plain[9] = {
            { 0xC1, 2, 0, 0, 512, 1, 0 }, { 0xC6, 2, 0, 0, 512, 2, 0 }, { 0xC2, 2, 0, 0, 512, 3, 0 },
            { 0xC7, 2, 0, 0, 512, 4, 0 }, { 0xC3, 2, 0, 0, 512, 5, 0 }, { 0xC8, 2, 0, 0, 512, 6, 0 },
            { 0xC4, 2, 0, 0, 512, 7, 0 }, { 0xC9, 2, 0, 0, 512, 8, 0 }, { 0xC5, 2, 0, 0, 512, 9, 0 },
        };
        img = build_ext(plain, 9, 1, &len);
        dsk_open(&d, img, len);
        upd765_reset(&u, &d, 1);
        const uint8_t c_fmt[6] = { 0x4D, 0, 2, 9, 0x52, 0xE5 };
        cmd(c_fmt, 6);
        expect("accepted: execution phase taking ids (msr B0)", upd765_msr(&u) == 0xB0);
        for (int k = 0; k < 9; k++) {
            const uint8_t id[4] = { 0, 0, (uint8_t)(0x41 + k), 2 };   /* system-format ids */
            cmd(id, 4);
        }
        int nr = results(res);
        expect("result 00 00 00 after nine ids", nr == 7 && res[0] == 0 && res[1] == 0 && res[2] == 0);
        n = read_data(0, 0, 0, 0x45, 0x45, buf, sizeof buf, res);
        int filled = n == 512;
        for (int k = 0; k < n && k < 512; k++) filled &= buf[k] == 0xE5;
        expect("new id &45 reads back 512 bytes of the filler", filled && res[1] == 0x80);
        n = read_data(0, 0, 0, 0xC1, 0xC1, buf, sizeof buf, res);
        expect("old id &C1 is gone: No Data", n == 0 && res[1] == 0x04);
        const uint8_t c_fmt8[6] = { 0x4D, 0, 2, 8, 0x52, 0xE5 };
        cmd(c_fmt8, 6);
        nr = results(res);
        expect("a different geometry is refused, nothing written", nr == 7 && res[0] == 0x40 && res[1] == 0x04);
        free(img);
    }

    printf(fails ? "%d FAILED\n" : "all sector checks passed\n", fails);
    return fails != 0;
}
