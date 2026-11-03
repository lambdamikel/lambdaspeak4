/*  The disc controller on the bus -- the write half.  GPL-3.  See fdc.h. */
#include <stdio.h>
#include <string.h>
#include "fdc.h"
#include "upd765.h"
#include "dsk.h"
#include "cpc_bus.h"
#ifdef PICO_ON_DEVICE
#include "pico.h"
#include "hardware/psram.h"
#include "hardware/xip_cache.h"
#else
#define xip_cache_clean_all()
#define __uninitialized_psram(g)
static int  psram_is_available(void) { return 1; }
#endif

static upd765_t  the_fdc;
static dsk_t     the_disc;
static uint8_t   enabled = 1;

/*  The store. One megabyte, which is four times the 194,816 bytes of a
 *  40-track single-sided DATA image and leaves room for the 42-track and
 *  double-sided variants a .dsk can describe. The board has 8 MB.
 *
 *  Uninitialised on purpose: this must NOT be zeroed at start-up, because
 *  not zeroing it is what lets an image survive a reflash. The header is
 *  what decides whether the bytes mean anything. */
#define DSK_CAP   (1024u * 1024u)
#define DSK_MAGIC 0x314B5344u               /* "DSK1" */

typedef struct {
    uint32_t magic, len, sum;
} img_hdr_t;

/*  The type is NAMED rather than anonymous, which is not a style choice:
 *  `static struct { ... } __uninitialized_psram("dsk") store;` puts the
 *  attribute on the TYPE, where GCC warns "'section' attribute does not
 *  apply to types" and ignores it. The megabyte then lands in .bss and the
 *  link fails with "region `RAM' overflowed by 950476 bytes" -- which names
 *  the symptom and not the cause. */
typedef struct {
    img_hdr_t hdr;
    uint8_t   data[DSK_CAP];
} img_store_t;

static img_store_t __uninitialized_psram("dsk") store;

static uint8_t  img_live;                   /* a disc is in the drive      */
static uint8_t  img_recovered;              /* ...and it predates this boot */

/*  What the store looked like at boot, kept for the report. */
static uint32_t found_magic, found_len, found_sum, found_calc;

static uint32_t sum32(const uint8_t *b, uint32_t n)
{
    uint32_t s = 0, i;
    for (i = 0; i < n; i++) s += b[i];
    return s;
}

/*  Hand the image to dsk.c and put it in the drive. Split out because both
 *  an upload and a recovery at boot end the same way. */
static int attach(uint32_t len)
{
    if (dsk_open(&the_disc, store.data, len) != DSK_OK) return 0;
    /*  Writable, because this is PSRAM and a CPC saving a file rewrites
     *  sectors in place. The host tests pass 1 here too. */
    upd765_reset(&the_fdc, &the_disc, 1);
    img_live = 1;
    return 1;
}

/*  Counters, because the first question about a new device on this bus is
 *  always "did anything reach it at all", and the PlayCity fault is what
 *  taught that the device's own state cannot answer that question. */
static uint32_t  n_data, n_motor, n_cmd, n_reset, n_read;
static uint32_t  n_served;              /* bytes queued for the data port */
static uint8_t   reads_on;

/*  The last few commands, by opcode, for the report. A ring rather than a
 *  single value: AMSDOS issues SPECIFY, RECALIBRATE, SENSE INT, SEEK and
 *  READ ID in a burst at boot, and seeing the sequence is the whole point --
 *  a single "last command" would only ever show the last of them. */
/*  Big enough for a whole directory read, not just the boot handshake: a
 *  CAT is SPECIFY, RECALIBRATE, SENSE INT, then a READ ID and a READ DATA per
 *  directory sector. Twelve truncated it in the middle of the interesting
 *  part. */
#define SEEN_N 32
static uint8_t   seen[SEEN_N];
static uint8_t   seen_n, seen_at;

/*  Opcode names, masked to five bits as the controller masks them. The upper
 *  three bits are MT, MF and SK, which change what a command does but not
 *  which command it is. */
static const char *cmd_name(uint8_t op)
{
    switch (op & 0x1Fu) {
        case 0x03: return "SPECIFY";
        case 0x04: return "SENSE DRIVE";
        case 0x05: return "WRITE DATA";
        case 0x06: return "READ DATA";
        case 0x07: return "RECALIBRATE";
        case 0x08: return "SENSE INT";
        case 0x0A: return "READ ID";
        case 0x0D: return "FORMAT TRACK";
        case 0x0F: return "SEEK";
        default:   return "?";
    }
}

void fdc_init(void)
{
    /*  No disc, and that is the honest state: the image lives in PSRAM and
     *  nothing uploads one yet. A uPD765 with an empty drive is a defined
     *  thing -- RECALIBRATE then SENSE INT answers 28 00, Not Ready -- and
     *  upd765.c implements it, so the controller behaves correctly rather
     *  than undefinedly while the drive is empty. */
    upd765_reset(&the_fdc, NULL, 0);
    n_data = n_motor = n_cmd = n_reset = n_read = 0;
    seen_n = seen_at = 0;
    img_live = img_recovered = 0;
    n_served = 0;

    /*  An image left in PSRAM by a previous boot. Checked rather than
     *  trusted: PSRAM comes up with whatever was in it, which after a cold
     *  start is noise that could pass a magic test by luck but will not pass
     *  a sum as well. Cheap -- a 190 KB sum off memory-mapped PSRAM is well
     *  under a millisecond, once, at start-up. */
    if (!psram_is_available()) return;
    /*  Keep what was found, so fdc_report() can say WHY a recovery failed.
     *  "empty" on its own cannot distinguish a cold start from a store that
     *  was there and got scrambled, and those want different answers. */
    found_magic = store.hdr.magic;
    found_len   = store.hdr.len;
    if (store.hdr.magic != DSK_MAGIC) return;
    if (store.hdr.len == 0u || store.hdr.len > DSK_CAP) return;
    found_sum  = store.hdr.sum;
    found_calc = sum32(store.data, store.hdr.len);
    if (found_calc != found_sum) return;
    if (attach(store.hdr.len)) img_recovered = 1;
}

uint8_t *fdc_image_buffer(uint32_t *cap)
{
    if (cap) *cap = DSK_CAP;
    if (!psram_is_available()) return 0;
    /*  Invalidate before a byte is written. An upload that is interrupted
     *  halfway must not leave a header claiming the old length over new
     *  bytes -- that would pass the magic test and fail the sum, which is
     *  survivable, but it would also leave a half-written disc attached in
     *  THIS session. */
    store.hdr.magic = 0u;
    img_live = img_recovered = 0;
    upd765_reset(&the_fdc, NULL, 0);
    return store.data;
}

int fdc_image_commit(uint32_t len)
{
    if (!psram_is_available() || !len || len > DSK_CAP) return 0;
    if (!attach(len)) return 0;
    store.hdr.len   = len;
    store.hdr.sum   = sum32(store.data, len);
    store.hdr.magic = DSK_MAGIC;            /* last: it is the valid flag */

    /*  AND THEN PUSH IT TO THE CHIP, or none of the above outlives a reset.
     *
     *  PSRAM is reached through the XIP cache, which is write-back: a store
     *  lands in a cache line and reaches the part only when that line is
     *  evicted. A reset discards the cache, so a header written and never
     *  evicted simply did not happen.
     *
     *  This was measured, not assumed. The first version wrote the header and
     *  nothing else, and after a reflash the store read back `magic 00000000,
     *  len 194816` -- the length right and the magic zero, both written by
     *  this function two lines apart. The length was the value the DATA
     *  writes had already flushed through; the magic was the later store,
     *  still sitting dirty when the board rebooted. Which is also why it
     *  failed SAFELY: the magic is written last precisely so that a
     *  half-committed header is not mistaken for a disc.  */
    xip_cache_clean_all();
    return 1;
}

const char *fdc_image_status(void)
{
    if (!psram_is_available()) return "no PSRAM -- nowhere to put one";
    if (!img_live)             return "empty";
    return img_recovered ? "loaded, survived the last reflash"
                         : "loaded this session";
}

void fdc_enable(int on) { enabled = (uint8_t)(on ? 1 : 0); }

void fdc_bus_reset(void)
{
    if (!enabled) return;
    n_reset++;
    upd765_reset(&the_fdc, NULL, 0);
}

void fdc_bus_read_seen(uint16_t addr)
{
    if (!enabled || addr != FDC_DATA) return;
    n_read++;
    /*  The byte is discarded: somebody else answered this read and we cannot
     *  see what they said. Calling through upd765_read() is the point --
     *  it advances the phase, steps the sector pointer and retires a result
     *  byte exactly as it would if we had served it. */
    (void)upd765_read(&the_fdc);
}

int fdc_bus_write(uint16_t addr, uint8_t data)
{
    if (!enabled) return 0;             /* let the address fall through */

    switch (addr) {
        case FDC_DATA:
            /*  Whether this byte is an opcode or a parameter is the
             *  controller's business, not ours -- it is counting down `want`.
             *  But the report wants the opcodes, and UPD_IDLE is exactly the
             *  state in which the next byte is one. Asking before the write
             *  rather than after, because the write is what changes it. */
            if (the_fdc.phase == UPD_IDLE) {
                seen[seen_at] = data;
                seen_at = (uint8_t)((seen_at + 1u) % SEEN_N);
                if (seen_n < SEEN_N) seen_n++;
                n_cmd++;
            }
            upd765_write(&the_fdc, data);
            n_data++;
            return 1;

        case FDC_MOTOR:
            upd765_motor(&the_fdc, data);
            n_motor++;
            return 1;

        default:
            return 0;
    }
}

/*  ---- answering reads ---------------------------------------------- */

void fdc_reads(int on)
{
    const uint8_t want = (uint8_t)(on ? 1 : 0);
    if (want == reads_on) return;
    reads_on = want;
    cpc_bus_fdc_lend(want);
    if (want) { cpc_bus_fdc_msr(upd765_msr(&the_fdc)); cpc_bus_fdc_fill_data(); }
}

int fdc_reads_on(void) { return reads_on; }

/*  The controller has a byte to give only in a phase where it is talking.
 *  UPD_IDLE and UPD_CMD are the controller LISTENING -- it is collecting an
 *  opcode or its parameters, and the Main Status Register says so with RQM
 *  set and DIO clear. Handing a byte over then would be answering a question
 *  nobody asked, and worse, upd765_read() in those phases has nothing
 *  meaningful to return. */
int fdc_data_ready(void)
{
    switch (the_fdc.phase) {
        case UPD_EXEC_READ:
        case UPD_RESULT:   return 1;
        default:           return 0;
    }
}

uint8_t fdc_next_byte(void)
{
    n_served++;
    return upd765_read(&the_fdc);
}

void fdc_tick(void)
{
    if (!reads_on) return;
    /*  Order matters. The status is what a CPC polls before it reads, so a
     *  stale MSR is what makes it read at the wrong moment; stocking the data
     *  first means the byte is already there when the new status says it is
     *  ready. */
    cpc_bus_fdc_fill_data();
    cpc_bus_fdc_msr(upd765_msr(&the_fdc));
}

void fdc_report(void)
{
    static const char *const phase[] = {
        "IDLE", "CMD", "EXEC READ", "EXEC WRITE", "EXEC FORMAT", "RESULT"
    };

    printf("-- fdc (writes only; reads are not answered yet) --\n");
    printf("emulation          : %s\n", enabled ? "on" : "off");
    printf("answering reads    : %s%s\n", reads_on ? "YES" : "no",
           reads_on ? "  (&FAEE and &FBFE are on loan -- no mirror, no DK)"
                    : "  (the real interface still owns &FB7E/&FB7F)");
    if (reads_on) {
        uint32_t mr, ms, dr, ds;
        cpc_bus_fdc_counts(&mr, &ms, &dr, &ds);
        printf("bytes we queued    : %u\n", (unsigned)n_served);
        printf("&FB7E reads served : %u   starved: %u%s\n",
               (unsigned)mr, (unsigned)ms,
               ms ? "   <-- the CPC read &7E instead of a status" : "");
        printf("&FB7F reads served : %u   starved: %u%s\n",
               (unsigned)dr, (unsigned)ds,
               ds ? "   <-- the CPC read &7F instead of data" : "");
    }
    printf("writes to &FB7F    : %u   of which commands: %u\n",
           (unsigned)n_data, (unsigned)n_cmd);
    printf("reads of &FB7F seen: %u   (answered by whoever else is on the "
           "bus; we follow the state)\n", (unsigned)n_read);
    printf("writes to &FA7E    : %u   motor now: %s\n",
           (unsigned)n_motor, the_fdc.motor ? "on" : "off");
    printf("peripheral resets  : %u\n", (unsigned)n_reset);
    printf("phase              : %s   msr would be %02x\n",
           phase[the_fdc.phase], upd765_msr(&the_fdc));
    printf("disc in the drive  : %s\n", fdc_image_status());
    printf("store at boot      : magic %08x (want %08x), len %u",
           (unsigned)found_magic, (unsigned)DSK_MAGIC, (unsigned)found_len);
    if (found_calc || found_sum)
        printf(", sum %08x vs %08x", (unsigned)found_calc, (unsigned)found_sum);
    puts("");

    /*  Zero writes is the one result worth calling out, because it is the
     *  PlayCity fault's signature and it looks identical to a machine that
     *  simply has not asked for a disc. */
    if (!n_data && !n_motor) {
        puts("nothing has reached it. If AMSDOS is present and a CAT was "
             "tried, check that fdc_is_write_port() is in the ISR's filter "
             "-- that is how PlayCity came out silent.");
        return;
    }

    printf("commands, oldest first (%u):\n ", (unsigned)seen_n);
    for (unsigned i = 0; i < seen_n; i++) {
        const unsigned k = (seen_at + SEEN_N - seen_n + i) % SEEN_N;
        printf(" %02x %-12s", seen[k], cmd_name(seen[k]));
        if ((i + 1) % 4 == 0 && i + 1 < seen_n) printf("\n ");
    }
    puts("");
}
