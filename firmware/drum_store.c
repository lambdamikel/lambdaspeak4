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
