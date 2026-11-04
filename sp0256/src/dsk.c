/*  Reading a CPC disc image.  LambdaSpeak 4, GPL-3.  See dsk.h.
 *
 *  The container is documented in Ulrich Doewich's CPCEMU notes, and the two
 *  variants differ in exactly one place: how you find the next track.
 *
 *      standard ("MV - CPC")   one track size at 0x32, a word, for all of
 *                              them. Track n is at 0x100 + n * size.
 *      EXTENDED                a size table from 0x34, one byte per track
 *                              holding the size / 256, and 0 for a track
 *                              that was never formatted. Track n is at
 *                              0x100 plus the sum of everything before it.
 *
 *  Which is why `toff` is computed once at open and nothing downstream cares
 *  which kind of image it is reading.
 *
 *  Sector data lengths differ the same way. A standard image gives only the
 *  size CODE in the sector header -- 128 << n -- and that is the whole truth.
 *  EXTENDED adds the ACTUAL length as a word at offset 6 of the sector entry,
 *  which is how it records an 8192-byte sector whose code says 512, or a
 *  weak sector stored several times over. Trusting the code on an EXTENDED
 *  image is the classic way to read a protected disc as garbage, so the
 *  actual length wins wherever it is present and non-zero.
 */
#include <string.h>
#include "dsk.h"

#define TRACK_HDR 0x100u            /* every track's header is 256 bytes */

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

int dsk_open(dsk_t *d, const uint8_t *img, uint32_t len)
{
    unsigned i, n;
    uint32_t at;

    memset(d, 0, sizeof *d);
    if (!img || len < TRACK_HDR) return DSK_E_SIGNATURE;

    /*  Only the first eight bytes are worth testing. The rest of the line is
     *  a free-text creator string, and images in the wild differ in it --
     *  "MV - CPCEMU", "MV - CPCBackup" and so on -- so matching the whole
     *  thing rejects perfectly good discs. */
    if (!memcmp(img, "EXTENDED", 8))      d->extended = 1;
    else if (!memcmp(img, "MV - CPC", 8)) d->extended = 0;
    else return DSK_E_SIGNATURE;

    d->img    = img;
    d->len    = len;
    d->tracks = img[0x30];
    d->sides  = img[0x31];

    if (d->tracks == 0 || d->tracks > DSK_MAX_TRACKS) return DSK_E_GEOMETRY;
    if (d->sides  == 0 || d->sides  > 2)              return DSK_E_GEOMETRY;

    n  = (unsigned)d->tracks * d->sides;
    at = TRACK_HDR;
    for (i = 0; i < n; i++) {
        uint32_t size;
        if (d->extended) {
            /*  A zero entry means the track is absent, not empty: there is
             *  no header for it and nothing is skipped. Say so with a 0
             *  offset and let dsk_track() report an unformatted track. */
            size = (uint32_t)img[0x34 + i] * 256u;
            if (size == 0) { d->toff[i] = 0; continue; }
        } else {
            size = rd16(img + 0x32);
        }
        if (at + TRACK_HDR > len) return DSK_E_TRUNCATED;
        d->toff[i] = at;
        at += size;
        if (at > len) return DSK_E_TRUNCATED;
    }
    return DSK_OK;
}

int dsk_track(const dsk_t *d, unsigned track, unsigned side, dsk_track_t *out)
{
    const uint8_t *t;
    uint32_t base, at;
    unsigned i, idx;
    int lengths_recorded;

    memset(out, 0, sizeof *out);
    if (!d->img || track >= d->tracks || side >= d->sides) return DSK_E_GEOMETRY;

    idx  = track * d->sides + side;
    base = d->toff[idx];
    if (base == 0) return DSK_E_TRUNCATED;     /* unformatted: count stays 0 */

    t = d->img + base;
    if (memcmp(t, "Track-Info", 10)) return DSK_E_TRUNCATED;

    out->track  = t[0x10];
    out->side   = t[0x11];
    out->n      = t[0x14];
    out->count  = t[0x15];
    out->gap3   = t[0x16];
    out->filler = t[0x17];
    if (out->count > DSK_MAX_SECTORS) out->count = DSK_MAX_SECTORS;

    /*  Sector data follows the header in the order the ids are listed, which
     *  is the order they physically pass the head -- so this walk must not be
     *  sorted. An interleaved or deliberately out-of-order track depends on
     *  it, and so does READ ID, whose whole job is to report that order. */
    /*  An extended image records each sector's length, and 0 is a real
     *  answer: an id with no data field behind it, which protection uses.
     *  But extended images written before the field was defined leave it 0
     *  everywhere. So a track trusts the field if any sector on it uses it,
     *  and only an all-zero track falls back to the size code -- otherwise
     *  one empty sector hands out the next one's bytes and shifts the rest. */
    {
        int any = 0;
        for (i = 0; d->extended && i < out->count; i++)
            if (rd16(t + 0x18 + i * 8 + 6)) any = 1;
        lengths_recorded = any;
    }
    at = base + TRACK_HDR;
    for (i = 0; i < out->count; i++) {
        const uint8_t *e = t + 0x18 + i * 8;
        dsk_sector_t  *s = &out->s[i];
        uint32_t       actual;

        s->c = e[0]; s->h = e[1]; s->r = e[2]; s->n = e[3];
        s->st1 = e[4]; s->st2 = e[5];

        actual = d->extended ? rd16(e + 6) : 0;
        s->len = lengths_recorded ? actual : (uint32_t)128u << (e[3] & 7u);
        s->off = at;
        at += s->len;
        if (at > d->len) { out->count = (uint8_t)i; break; }  /* truncated */
    }
    return DSK_OK;
}

const dsk_sector_t *dsk_find(const dsk_track_t *t, uint8_t r)
{
    unsigned i;
    for (i = 0; i < t->count; i++) if (t->s[i].r == r) return &t->s[i];
    return 0;
}

const uint8_t *dsk_data(const dsk_t *d, const dsk_sector_t *s)
{
    if (!d->img || !s || s->off + s->len > d->len) return 0;
    return d->img + s->off;
}
