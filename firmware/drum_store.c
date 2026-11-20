/* LambdaDrum's sample store, in flash.  LambdaSpeak 4, GPL-3.
 *
 * This replaces the 25LC1024 SPI EEPROM. The top 128 KB of the Core2350B's
 * 16 MB is reserved and numbered exactly as the EEPROM's pages were, so
 * legacy software and existing sample disks address it unchanged.
 *
 * Reads are memory-mapped and go through the XIP cache, rather than an SPI
 * transaction per byte inside the audio loop. That per-byte transaction is
 * what held LambdaSpeak 3 to four voices at around 16 kHz; neither limit
 * survives here.
 *
 * These two functions override the weak defaults in lambdadrum.c, which is
 * also what keeps that file's 128 KB fallback buffer out of RAM.
 */
#include "hangrec.h"
#include <string.h>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "lambdadrum.h"
#include "rom_emu.h"      /* ROM_SLOTS, ROM_SIZE: the layout below us */

/* The reserved region sits at the very top of flash, as far from the program
   as the part allows. One byte of page number caps a bank at 128 KB, but
   16 MB leaves room for many banks if the protocol ever grows one. */
#define LD_FLASH_OFFSET (PICO_FLASH_SIZE_BYTES - LD_STORE_BYTES)

const uint8_t *ld_store(void)
{
    return (const uint8_t *)(XIP_BASE + LD_FLASH_OFFSET);
}

/*  The sample table, which has to outlive a power cycle.
 *
 *  Note mode cannot work from page numbers alone: it needs each sample's
 *  native rate and root note, and those were RAM-only. So after a reset the
 *  sample *data* sat in flash with nothing describing it, and note mode
 *  reported an empty table while a perfectly good kit was still there.
 *
 *  The table has a sector of its own, below the ROM images and their config
 *  (see below), so the store's own page numbering is untouched and legacy
 *  software addressing pages 1-255 cannot reach it. The store owns the table
 *  rather than mirroring lambdadrum.c's copy: one source of truth, and
 *  ld_table_set() pushes each entry into the engine as it goes.
 *
 *  Names are carried too. They cost 8 bytes an entry and they are what lets a
 *  console listing or a demo say "snare" instead of "page 9".
 */
/*  The sector below the ROM images and their config, NOT the one below the
 *  store.
 *
 *  "The sector immediately below the sample store", where it first went,
 *  was wrong: rom_hw.c puts the 16 KB images in the
 *  flash immediately below the store, so one sector below the store is the
 *  LAST SECTOR OF THE TOP SLOT. Every ld_table_save() erased a quarter of whatever ROM
 *  was in that slot. The SRAM mirror kept serving the good copy until the
 *  next boot, so nothing complained at the time.
 *
 *  The arithmetic has to match rom_hw.c's. It used to be spelled out here as
 *  a second copy of the numbers "and asserted below" -- except that there was
 *  no assert, and the copy is exactly how the table came to sit inside slot 3
 *  in the first place. So take the two constants from the header that owns
 *  them: now the layout cannot drift, and growing ROM_SLOTS moves the table
 *  with the images instead of leaving it underneath them. */
#define LD_ROM_SLOTS    ROM_SLOTS
#define LD_ROM_SIZE     ROM_SIZE
#define LD_TABLE_OFFSET (LD_FLASH_OFFSET - LD_ROM_SLOTS * LD_ROM_SIZE \
                         - 2u * FLASH_SECTOR_SIZE)
/*  The promise the old comment made and did not keep: the table and the
    config sector sit immediately below the images, in that order, and
    neither may reach into them. */
_Static_assert(LD_TABLE_OFFSET + 2u * FLASH_SECTOR_SIZE
               == LD_FLASH_OFFSET - ROM_SLOTS * ROM_SIZE,
               "the drum table must sit below the ROM images, not inside one");

#define LD_TABLE_MAGIC  0x4B54444Cu      /* "LDTK" little-endian */
#define LD_TABLE_VER    1u

typedef struct {
    uint32_t    magic, ver;
    uint32_t    count;                       /* highest index used, plus one */
    ld_sample_t s[LD_MAX_SAMPLES];
    char        name[LD_MAX_SAMPLES][8];
} ld_table_t;

static ld_table_t tbl;

void ld_table_set(unsigned i, const ld_sample_t *s, const char *name)
{
    if (i >= LD_MAX_SAMPLES || !s) return;
    tbl.s[i] = *s;
    memset(tbl.name[i], 0, sizeof tbl.name[i]);
    if (name) {
        unsigned k;
        for (k = 0; k < sizeof tbl.name[i] && name[k]; k++) tbl.name[i][k] = name[k];
    }
    if (i + 1 > tbl.count) tbl.count = i + 1;
    ld_set_sample(i, s);                     /* the engine, kept in step */
}

int ld_table_count(void) { return (int)tbl.count; }

const char *ld_table_name(unsigned i)
{
    return (i < LD_MAX_SAMPLES && tbl.name[i][0]) ? tbl.name[i] : "";
}

int ld_table_get(unsigned i, ld_sample_t *out)
{
    if (i >= LD_MAX_SAMPLES || !out) return 0;
    *out = tbl.s[i];
    return tbl.s[i].n_pages != 0;
}

/*  A whole upload is staged in SRAM and written to flash afterwards.
 *
 *  One sector at a time, committed as it filled, is what crashed the CPC
 *  halfway through GHOST.BAS. An erase parks both cores and disables
 *  interrupts for tens of milliseconds; the upper-ROM select is handled in
 *  cpc_bus's write interrupt; and the CPC takes an interrupt every 1/300 s
 *  whose return needs that mapping. A 34-page |PCMUP erased and reprogrammed
 *  34 times mid-transfer, so the CPC was returned into a ROM that was not
 *  being served, and died. Nothing in the bus counters showed it, because
 *  nothing was dropped or starved -- the card simply was not there for 20 ms
 *  at a time.
 *
 *  16 sectors is 64 KB, which covers the 127 pages a single |PCMUP can move
 *  (pcmxfer's byte count is 16-bit, so 65024 bytes is its ceiling). A write
 *  outside the staged window commits what is held and starts a new one, which
 *  for a contiguous upload never happens.  */
#define STAGE_SECTORS   16u
#define STAGE_BYTES     (STAGE_SECTORS * FLASH_SECTOR_SIZE)
#define NO_BASE         0xFFFFFFFFu

static uint8_t  stage[STAGE_BYTES];
static uint32_t stage_base = NO_BASE;   /* sector-aligned store offset */
static uint16_t stage_live;             /* sectors read in from flash   */
static uint16_t stage_dirty;            /* sectors changed since then   */
static bool     table_dirty;
static bool     erase_all;              /* the whole store, on the next commit */
static unsigned erase_next;             /* how far through it we are           */

/*  Erase and program one sector. Neither core may execute from flash while
    this runs, and DECtalk is on core 1. */
static void burn(uint32_t flash_off, const uint8_t *src)
{
    uint32_t ints;

    multicore_lockout_start_blocking();
    ints = save_and_disable_interrupts();
    flash_range_erase(flash_off, FLASH_SECTOR_SIZE);
    flash_range_program(flash_off, src, FLASH_SECTOR_SIZE);
    restore_interrupts(ints);
    multicore_lockout_end_blocking();
    hangrec_main_hb++;      /* a flash write is progress: see hangrec.c */
}

/*  &F8 used to write 128 KB of 0xFF through ld_store_write(). That was
 *  wasteful before and broken after staging: 32 sectors is two 64 KB windows,
 *  so the second one forced a synchronous commit from inside the write path
 *  -- 16 erases with interrupts off while the CPC sat in the |PCMERASE RSX,
 *  executing from this card's ROM. The |PCMUP crash, exactly, in a command
 *  nobody had tried yet. It also verified by reading flash that the staging
 *  buffer had not reached, so it would have reported a clean erase as dirty.
 *
 *  An erase leaves 0xFF on its own, so there is nothing to program. */
void ld_store_erase(void) { erase_all = true; erase_next = 0; }

int ld_store_commit_pending(void)
{
    return stage_dirty != 0u || table_dirty || erase_all;
}

/*  Erase one sector, with nothing to program after it. */
static void scrub(uint32_t flash_off)
{
    uint32_t ints;

    multicore_lockout_start_blocking();
    ints = save_and_disable_interrupts();
    flash_range_erase(flash_off, FLASH_SECTOR_SIZE);
    restore_interrupts(ints);
    multicore_lockout_end_blocking();
    hangrec_main_hb++;      /* a flash write is progress: see hangrec.c */
}

/*  Burn the staged sectors now, for the one caller that cannot wait: a write
    that has left the window and needs it emptied before it is moved. */
static void flush_stage(void)
{
    unsigned k;

    for (k = 0; k < STAGE_SECTORS; k++) {
        if (!(stage_dirty & (1u << k))) continue;
        burn(LD_FLASH_OFFSET + stage_base + k * FLASH_SECTOR_SIZE,
             stage + k * FLASH_SECTOR_SIZE);
    }
    stage_dirty = 0u;
    stage_live  = 0u;
    stage_base  = NO_BASE;
}

/*  ONE sector per call, and the caller spaces the calls out.
 *
 *  All 32 at once is what made |PCMERASE stutter: each erase parks core 1,
 *  which is where DECtalk runs, for tens of milliseconds, and the audio ring
 *  is 2048 samples -- 93 ms at 22050 -- so one stall is absorbed and
 *  thirty-two back to back are 640 ms of nothing. The speech came out chopped
 *  with the ring replaying whatever was still in it underneath.
 *
 *  Spread out, each stall is shorter than the buffer and the mixer refills in
 *  between, so the whole erase costs about a second and is inaudible. */
void ld_store_commit(void)
{
    unsigned k;

    if (erase_all) {
        /* Nothing staged can outlive this, so drop the window first. */
        stage_dirty = 0u; stage_live = 0u; stage_base = NO_BASE;
        scrub(LD_FLASH_OFFSET + erase_next * FLASH_SECTOR_SIZE);
        if (++erase_next >= LD_STORE_BYTES / FLASH_SECTOR_SIZE) {
            erase_all  = false;
            erase_next = 0;
        }
        return;
    }

    for (k = 0; k < STAGE_SECTORS; k++) {
        if (!(stage_dirty & (1u << k))) continue;
        burn(LD_FLASH_OFFSET + stage_base + k * FLASH_SECTOR_SIZE,
             stage + k * FLASH_SECTOR_SIZE);
        stage_dirty &= (uint16_t)~(1u << k);
        if (!stage_dirty) { stage_live = 0u; stage_base = NO_BASE; }
        return;
    }

    if (table_dirty) {
        static uint8_t buf[FLASH_SECTOR_SIZE];
        tbl.magic = LD_TABLE_MAGIC;
        tbl.ver   = LD_TABLE_VER;
        memset(buf, 0xFF, sizeof buf);
        memcpy(buf, &tbl, sizeof tbl < sizeof buf ? sizeof tbl : sizeof buf);
        /*  Only if it is actually different.
         *
         *  This is the one sector anything touches repeatedly: |PCMDEF marks
         *  it on every call, and GHOST.BAS calls |PCMDEF before every single
         *  menu option, so playing the sample twenty times was twenty erases
         *  of the same 4 KB. A sector is good for about 100,000, so that was
         *  never going to be reached by hand -- but it is the pattern that
         *  matters once a disc image is being written, and a memcmp is
         *  cheaper than the erase it skips. */
        if (memcmp(buf, (const void *)(XIP_BASE + LD_TABLE_OFFSET),
                   sizeof buf) != 0)
            burn(LD_TABLE_OFFSET, buf);
        table_dirty = false;
    }
}

/*  Make sure sector k of the staged window holds what flash holds, so the
    bytes this upload does not touch survive. */
static void stage_fault(unsigned k)
{
    if (stage_live & (1u << k)) return;
    memcpy(stage + k * FLASH_SECTOR_SIZE,
           ld_store() + stage_base + k * FLASH_SECTOR_SIZE,
           FLASH_SECTOR_SIZE);
    stage_live |= (uint16_t)(1u << k);
}

/*  Write the table out, and read it back in at boot.
 *
 *  Its own sector, so saving the table never disturbs sample data and vice
 *  versa. Same lockout discipline as the store: neither core may execute from
 *  flash mid-write, and DECtalk runs from flash on core 1. */
void ld_table_save(void)
{
    table_dirty = true;            /* ld_store_commit() writes it, when idle */
}

int ld_table_load(void)
{
    const ld_table_t *f = (const ld_table_t *)(XIP_BASE + LD_TABLE_OFFSET);
    unsigned i;

    if (f->magic != LD_TABLE_MAGIC || f->ver != LD_TABLE_VER) return 0;
    if (f->count > LD_MAX_SAMPLES) return 0;

    tbl = *f;
    for (i = 0; i < tbl.count; i++)
        if (tbl.s[i].n_pages) ld_set_sample(i, &tbl.s[i]);
    return (int)tbl.count;
}

void ld_store_write(uint32_t off, const uint8_t *data, uint32_t n)
{
    if (off >= LD_STORE_BYTES) return;
    if (off + n > LD_STORE_BYTES) n = LD_STORE_BYTES - off;

    while (n) {
        uint32_t sec  = off & ~(uint32_t)(FLASH_SECTOR_SIZE - 1);
        uint32_t skip = off - sec;
        uint32_t take = FLASH_SECTOR_SIZE - skip;
        unsigned k;

        if (take > n) take = n;

        /* Open a window, or move it if this write has left the old one. */
        if (stage_base == NO_BASE) stage_base = sec;
        if (sec < stage_base || sec >= stage_base + STAGE_BYTES) {
            flush_stage();              /* all of it: the window is moving */
            stage_base = sec;
        }

        k = (unsigned)((sec - stage_base) / FLASH_SECTOR_SIZE);
        stage_fault(k);
        memcpy(stage + k * FLASH_SECTOR_SIZE + skip, data, take);
        stage_dirty |= (uint16_t)(1u << k);

        off += take; data += take; n -= take;
    }
}
