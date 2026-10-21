/* LambdaDrum's sample store, in flash.  LambdaSpeak 4, GPL-3.
 *
 * This replaces the 25LC1024 SPI EEPROM. The top 128 KB of the PGA2350's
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
#include <string.h>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "lambdadrum.h"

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
 *  The table lives in the sector immediately below the sample store, so the
 *  store's own page numbering is untouched and legacy software addressing
 *  pages 1-255 cannot reach it. The store owns the table rather than mirroring
 *  lambdadrum.c's copy: one source of truth, and ld_table_set() pushes each
 *  entry into the engine as it goes.
 *
 *  Names are carried too. They cost 8 bytes an entry and they are what lets a
 *  console listing or a demo say "snare" instead of "page 9".
 */
#define LD_TABLE_OFFSET (LD_FLASH_OFFSET - FLASH_SECTOR_SIZE)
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

/* One sector held in RAM at a time: 4 KB rather than the 128 KB a whole-image
   buffer would cost. Uploads happen when nothing is playing, so the stall
   while a sector is erased and programmed is not audible. */
static uint8_t  sector[FLASH_SECTOR_SIZE];
static uint32_t sector_base = 0xFFFFFFFFu;   /* which sector is held, if any */
static bool     sector_dirty;

static void commit(void)
{
    uint32_t ints;

    if (!sector_dirty) return;

    /* Neither core may execute from flash while it is being written, and
       DECtalk runs from flash on core 1. */
    multicore_lockout_start_blocking();
    ints = save_and_disable_interrupts();

    flash_range_erase(LD_FLASH_OFFSET + sector_base, FLASH_SECTOR_SIZE);
    flash_range_program(LD_FLASH_OFFSET + sector_base, sector, FLASH_SECTOR_SIZE);

    restore_interrupts(ints);
    multicore_lockout_end_blocking();

    sector_dirty = false;
}

static void load(uint32_t base)
{
    if (base == sector_base) return;
    commit();
    memcpy(sector, ld_store() + base, FLASH_SECTOR_SIZE);
    sector_base = base;
}

/*  Write the table out, and read it back in at boot.
 *
 *  Its own sector, so saving the table never disturbs sample data and vice
 *  versa. Same lockout discipline as the store: neither core may execute from
 *  flash mid-write, and DECtalk runs from flash on core 1. */
void ld_table_save(void)
{
    static uint8_t buf[FLASH_SECTOR_SIZE];
    uint32_t ints;

    tbl.magic = LD_TABLE_MAGIC;
    tbl.ver   = LD_TABLE_VER;

    memset(buf, 0xFF, sizeof buf);
    memcpy(buf, &tbl, sizeof tbl < sizeof buf ? sizeof tbl : sizeof buf);

    commit();                      /* do not leave a dirty sample sector */

    multicore_lockout_start_blocking();
    ints = save_and_disable_interrupts();
    flash_range_erase(LD_TABLE_OFFSET, FLASH_SECTOR_SIZE);
    flash_range_program(LD_TABLE_OFFSET, buf, FLASH_SECTOR_SIZE);
    restore_interrupts(ints);
    multicore_lockout_end_blocking();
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
        uint32_t base = off & ~(uint32_t)(FLASH_SECTOR_SIZE - 1);
        uint32_t skip = off - base;
        uint32_t take = FLASH_SECTOR_SIZE - skip;
        if (take > n) take = n;

        load(base);
        memcpy(sector + skip, data, take);
        sector_dirty = true;

        off += take; data += take; n -= take;
    }
    /* Flushed immediately: an upload that is interrupted should leave the
       store consistent up to the last byte accepted, not lose a sector. */
    commit();
}
