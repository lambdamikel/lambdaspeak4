/* CPC expansion-ROM emulation.  LambdaSpeak 4, GPL-3.
 *
 * Houses TFM's LambdaSpeak III RSX ROM, so the card brings its own command
 * set rather than needing a ROM board beside it.
 *
 * The ROM image is NOT vendored here -- it is third-party. It is uploaded
 * into flash over the protocol (&F6), exactly as sample data is, which also
 * means it can be swapped without rebuilding.
 *
 * A second RP2040 was the original plan for this. It turned out not to be
 * needed: the main chip already has A0-A15 and D0-D7 wired for cpc_bus, so
 * ROM emulation costs two more pins rather than a whole chip. What it does
 * need is to answer inside a Z80 memory cycle, which no CPU here has the
 * slack for -- so the path is PIO to DMA to PIO and never touches a core.
 * See rom_emu.pio. If that timing does not hold on real hardware, the second
 * chip is still the fallback and this code moves to it unchanged.
 */
#ifndef LS4_ROM_EMU_H
#define LS4_ROM_EMU_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

#define ROM_SIZE      16384u    /* one CPC expansion ROM */
#define ROM_SLOTS     8u        /* 128 KB of flash, below the sample store */
/*  Eight, and the CPC is what decides that rather than this card. Its
    firmware walks ROM numbers 0 to 15 and no further -- `ld c,$0f` in the
    kernel's ROM walk -- of which 0 is BASIC and 7 is AMSDOS on a disc
    machine, so fourteen numbers exist for everyone's expansion ROMs put
    together. Eight is a generous share of that and costs 128 KB of the
    RP2350's 520 KB.

    The images have to live in SRAM, which is what makes this the
    expensive constant: see rom_hw.c on why flash cannot serve them.
    `rom_dirty` in rom_hw.c is a uint8_t of one bit per slot, so eight is
    exactly its width and nine would need it widened. */
#define ROM_NUM_NONE  0xFFu     /* slot answers to no ROM number          */

/* Called once at start-up. Loads the slot-to-ROM-number map that was saved
   last time: the CPC only scans for expansion ROMs during its boot ROM
   walk, so an assignment made afterwards does nothing until the machine is
   reset -- and if it did not survive a power cycle, the ROM would never be
   found at all. */
void ld_rom_init(void);

/* Persist the map. Overridden by the firmware to write a flash sector;
   the host default keeps it in memory. */
void ld_rom_save_numbers(const uint8_t *numbers);
void ld_rom_load_numbers(uint8_t *numbers);

/* Where slot `s` lives, for reading and for the PIO base register. */
const uint8_t *ld_rom_image(unsigned s);

/* Upload: &F6 sends a slot then ROM_SIZE bytes. */
/*  Writes the SRAM image the bus reads, so the new ROM is live at once, and
    marks the slot for flash. Flash is written by the two below, from the main
    loop, because an erase parks both cores -- and |ROMUP streams 16 KB with
    the CPC sitting in the transfer loop, fetching that loop from this card.
    See drum_store.c for the same story about the sample store. */
void ld_rom_write(unsigned s, uint32_t off, const uint8_t *d, uint32_t n);
int  ld_rom_commit_pending(void);
void ld_rom_commit(void);          /* one 4 KB sector a call */

/*  False for the slot the CPC is executing from. Rewriting that one changes
    the code under the program doing the rewriting, which no amount of
    deferral can make safe. */
int  ld_rom_writable(unsigned s);

/* Which CPC ROM number this slot answers to. TFM's ROM conventionally sits
   at 1..7 with the other background ROMs. ROM_NUM_NONE disables the slot,
   and is the only off switch there is -- a separate enable byte would be
   redundant, and &C4 belongs to LambdaSpeak FS's echo-byte mode. */
void    ld_rom_set_number(unsigned s, uint8_t rom_number);
uint8_t ld_rom_number(unsigned s);

/* The CPC selects a ROM by writing its number to &DFxx. cpc_bus passes those
   writes here; the answer is which slot should now be answering, or -1. */
void ld_rom_select(uint8_t rom_number);
int  ld_rom_active_slot(void);
/*  The fast select (firmware, rom_hw.c): selects applied by PIO and DMA in
    about 0.15 us instead of by the bus interrupt. Off at boot; `QS` on the
    console. ld_rom_numbers_changed() is how the firmware hears of a new map. */
void ld_rom_fast_select(int on);
int  ld_rom_fast_select_on(void);
int  ld_rom_hw_applies_selects(void);
void ld_rom_numbers_changed(const uint8_t *numbers);
/* Selects of the ROM that was already being served -- a no-op now. */
unsigned ld_rom_reselects(void);
uint32_t ld_rom_served_count(void);     /* bytes served, ever */

/* The execution trace, firmware only -- see rom_hw.c. */
void rom_trace_event(uint8_t kind, uint16_t addr, uint8_t data);
void rom_trace_trigger(void);
void rom_trace_init(void);
int  rom_trace_borrows(unsigned s);
void rom_trace_release_slot(unsigned s);
void rom_trace_arm(void);
void rom_trace_free(void);              /* console 'z': no trigger, no freeze */
void rom_trace_dump(void);
/* Diagnostics: how many ROM selects have been seen, how many matched one of
   our slots, and the last few numbers asked for. */
void ld_rom_select_stats(unsigned *calls, unsigned *hits,
                         const uint8_t **ring, unsigned *ring_n,
                         unsigned *ring_at);

#ifdef __cplusplus
}
#endif
#endif
