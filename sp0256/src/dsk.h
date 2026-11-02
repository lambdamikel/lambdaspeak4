/*  Reading a CPC disc image -- the .dsk and .edsk container.  GPL-3.
 *
 *  This is the half of disc emulation that has nothing to do with the bus: it
 *  turns an image in memory into the two questions a uPD765 actually asks.
 *
 *      READ ID    what sectors are on this track, in the order they pass
 *                 under the head?            -> dsk_track()
 *      READ DATA  give me the sector whose id is (C,H,R,N) on this track,
 *                 and the status bytes that came with it.
 *                                            -> dsk_find() / dsk_data()
 *
 *  Everything is answered by pointing into the image rather than copying out
 *  of it, because the image will live in PSRAM and the DMA that feeds the
 *  state machine wants an address, not a buffer.
 *
 *  Two formats, and the survey that says both matter. Of the 107 CPC images
 *  on Michael's machine, 71 are EXTENDED and 36 are standard -- so EXTENDED
 *  is simply what the dumping tools emit and is no indication of copy
 *  protection. All 107 proved to be plain 9x512 with contiguous ids, so the
 *  exotic geometry that EXTENDED exists to describe is supported here because
 *  the container requires it, not because anything needs it yet.
 */
#ifndef DSK_H
#define DSK_H

#include <stdint.h>
#include <stddef.h>

#define DSK_MAX_SECTORS 29          /* what one 256-byte track header holds */
#define DSK_MAX_TRACKS  85          /* the header's own limit is one byte   */

/*  One sector's id as the controller sees it. C,H,R,N are the four bytes a
 *  READ ID returns and the four a READ DATA is matched against; st1 and st2
 *  are the status bytes the dump recorded, which is how a deliberately bad
 *  sector stays bad. */
typedef struct {
    uint8_t  c, h, r, n;            /* cylinder, head, record, size code    */
    uint8_t  st1, st2;              /* FDC status 1 and 2, as dumped        */
    uint32_t off;                   /* where its data is, from image start  */
    uint32_t len;                   /* and how much of it there is          */
} dsk_sector_t;

typedef struct {
    uint8_t      track, side;
    uint8_t      n;                 /* size code shared by the track        */
    uint8_t      count;             /* sectors in this track                */
    uint8_t      gap3, filler;
    dsk_sector_t s[DSK_MAX_SECTORS];
} dsk_track_t;

typedef struct {
    const uint8_t *img;
    uint32_t       len;
    uint8_t        tracks, sides;
    int            extended;
    /*  Where each track's 256-byte header begins. Computed once at open:
     *  a standard image has one track length for all of them, an EXTENDED
     *  image has a byte per track and they vary, and both are answered the
     *  same way afterwards. 0 means the track is not in the image at all,
     *  which EXTENDED uses for an unformatted track. */
    uint32_t       toff[DSK_MAX_TRACKS * 2];
} dsk_t;

/*  Returns 0 on success, or a negative code. Nothing is copied: `img` must
 *  outlive the dsk_t, which on the card means it stays in PSRAM. */
#define DSK_OK          0
#define DSK_E_SIGNATURE -1          /* neither "MV - CPC" nor "EXTENDED"    */
#define DSK_E_TRUNCATED -2          /* the image stops inside a track       */
#define DSK_E_GEOMETRY  -3          /* more tracks or sides than can exist  */
int dsk_open(dsk_t *d, const uint8_t *img, uint32_t len);

/*  The sector list for one track, in physical order -- which is the order
 *  READ ID must report and is not necessarily sorted. Returns 0, or
 *  DSK_E_TRUNCATED for a track that is not there (unformatted), in which case
 *  `out->count` is 0 and that is a legitimate answer to give the controller. */
int dsk_track(const dsk_t *d, unsigned track, unsigned side, dsk_track_t *out);

/*  Find a sector by its record id on a track, the way READ DATA does.
 *  Returns NULL if no sector on the track carries that id. */
const dsk_sector_t *dsk_find(const dsk_track_t *t, uint8_t r);

/*  The bytes of a sector, straight out of the image. */
const uint8_t *dsk_data(const dsk_t *d, const dsk_sector_t *s);

#endif
