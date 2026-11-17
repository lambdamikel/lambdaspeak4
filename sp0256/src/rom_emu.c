/* CPC expansion-ROM emulation. LambdaSpeak 4, GPL-3. */
#include "rom_emu.h"

/*  The firmware overrides these; the host harness has no flash and no SRAM
    mirror to stage into. */
__attribute__((weak)) int  ld_rom_commit_pending(void) { return 0; }
__attribute__((weak)) void ld_rom_commit(void) { }
__attribute__((weak)) int  ld_rom_writable(unsigned s) { (void)s; return 1; }
#include "lambdadrum.h"
#include <string.h>
#include "ls4_hot.h"


/* Initialised to "answers to nothing", not to zero. A static array would
   otherwise start as all zeros, which is ROM number 0 -- BASIC -- and every
   slot would fight the internal ROM before anything had configured it.
   ld_rom_init() loads the saved map over the top; this is the safe state if
   it is ever not called. */
static uint8_t  rom_number[ROM_SLOTS] = {
    ROM_NUM_NONE, ROM_NUM_NONE, ROM_NUM_NONE, ROM_NUM_NONE,
    ROM_NUM_NONE, ROM_NUM_NONE, ROM_NUM_NONE, ROM_NUM_NONE
};
/*  Spelled out rather than left short: C zero-fills the entries you omit, and
    zero is ROM 0, which is BASIC. A slot that silently defaulted to fighting
    the internal ROM is precisely what this initialiser exists to prevent, so
    the count is asserted rather than trusted. */
_Static_assert(ROM_SLOTS == 8, "rom_number's initialiser lists one per slot");
static uint8_t  selected = ROM_NUM_NONE;
static int      active = -1;

/* Default store, as in lambdadrum.c: real enough for the host harness, and
   garbage-collected on the firmware, which overrides both hooks to point at
   flash above the sample store. */
static uint8_t rom_default[ROM_SLOTS * ROM_SIZE];

/* Overridden on the firmware, where changing slot means repointing the PIO
   state machine's base register at another image. */
__attribute__((weak)) void ld_rom_point_at(const uint8_t *image) { (void)image; }

/*  Also the firmware's. Non-zero while selects are applied in hardware (the
 *  fast select, rom_hw.c): a select from the bus then only has to be booked
 *  here, because the card is already serving the new slot by the time the
 *  interrupt runs. A change of MAPPING still goes to ld_rom_point_at(),
 *  since no select happened for the hardware to see. */
__attribute__((weak)) int LS4_HOT(ld_rom_hw_applies_selects)(void) { return 0; }
__attribute__((weak)) void ld_rom_numbers_changed(const uint8_t *n) { (void)n; }
static volatile uint8_t remapping;      /* ld_rom_set_number() is re-selecting */

__attribute__((weak)) const uint8_t *ld_rom_image(unsigned s)
{
    return rom_default + (s % ROM_SLOTS) * ROM_SIZE;
}

__attribute__((weak)) void ld_rom_write(unsigned s, uint32_t off,
                                        const uint8_t *d, uint32_t n)
{
    if (s >= ROM_SLOTS || off >= ROM_SIZE) return;
    if (off + n > ROM_SIZE) n = ROM_SIZE - off;
    memcpy(rom_default + s * ROM_SIZE + off, d, n);
}

/* Host default: the map lives in memory and starts empty. The firmware
   overrides both of these with a flash sector. */
__attribute__((weak)) void ld_rom_save_numbers(const uint8_t *n) { (void)n; }
__attribute__((weak)) void ld_rom_load_numbers(uint8_t *n)
{
    unsigned s;
    for (s = 0; s < ROM_SLOTS; s++) n[s] = ROM_NUM_NONE;
}

/* Loads the saved map and stops answering until a number matches. Images and
   assignments both survive: they live in flash, and neither a protocol reset
   nor a power cycle should cost the user a 16 KB upload or a reconfiguration
   the CPC can only act on at boot. */
void ld_rom_init(void)
{
    ld_rom_load_numbers(rom_number);
    ld_rom_numbers_changed(rom_number);
    selected = ROM_NUM_NONE;
    active   = -1;
    ld_rom_point_at(0);
}

/*  The firmware overrides this: its execution trace may be borrowing a silent
 *  slot's SRAM, and has to give it back before the slot answers again. */
__attribute__((weak)) void ld_rom_slot_touched(unsigned s) { (void)s; }

void ld_rom_set_number(unsigned s, uint8_t n)
{
    if (s >= ROM_SLOTS) return;
    if (rom_number[s] == n) return;
    ld_rom_slot_touched(s);
    rom_number[s] = n;
    ld_rom_save_numbers(rom_number);
    ld_rom_numbers_changed(rom_number);
    remapping = 1;
    ld_rom_select(selected);       /* the mapping may have just changed */
    remapping = 0;
}

uint8_t ld_rom_number(unsigned s)
{
    return s < ROM_SLOTS ? rom_number[s] : ROM_NUM_NONE;
}

/* A write to &DFxx. The CPC broadcasts the number to every expansion, and
   each answers only for its own -- so an unmatched number is not an error,
   it means another card is being addressed and this one must go quiet. */
/* Which ROM numbers the CPC has asked for, and whether any were ours.
   The question this answers is the first one to ask when a ROM is not
   found: is the card never being selected, or being selected and not
   answering? Those have nothing in common. */
#define SEL_N 16
static uint8_t  sel_ring[SEL_N];
static unsigned sel_at, sel_count, sel_hits, sel_reselects;

unsigned ld_rom_reselects(void) { return sel_reselects; }

void ld_rom_select_stats(unsigned *calls, unsigned *hits,
                         const uint8_t **ring, unsigned *ring_n,
                         unsigned *ring_at)
{
    *calls = sel_count; *hits = sel_hits;
    *ring = sel_ring;   *ring_n = SEL_N; *ring_at = sel_at;
}

/*  Called from the bus watcher's interrupt, which is why it is in SRAM: until
 *  this returns, the card is still answering for the PREVIOUS selection.
 *  Measured on the card from flash: never under 2 us, up to 30, and worse
 *  once the disc image is streaming through the same XIP cache. */
void LS4_HOT(ld_rom_select)(uint8_t n)
{
    unsigned s;
    int found = -1;

    sel_ring[sel_at] = n;
    sel_at = (sel_at + 1u) % SEL_N;
    sel_count++;

    selected = n;

    /* A slot with no number assigned answers to nothing, which is the whole
       of the enable logic: there is no separate on switch, because &D0 with
       a ROM number of 255 already is one. */
    /*  On a 664 or 6128, never 7. Their AMSDOS answers ROM 7 whatever ROMDIS
     *  says: tried on a 6128 on 2026-11-06 with Parados in a slot at 7, the
     *  card served Parados's code, no Parados banner appeared, and the
     *  machine came up on its own AMSDOS -- both were driving the data bus. */
    for (s = 0; s < ROM_SLOTS; s++) {
        if (rom_number[s] != ROM_NUM_NONE && rom_number[s] == n
#ifdef LS4_CPC_664_6128
            && n != 7u
#endif
           ) {
            found = (int)s;
            sel_hits++;
            break;
        }
    }

    /*  **Writing the number that is already selected changes nothing.** On a
     *  real ROM board it is a latch being loaded with what it already holds.
     *  Here it used to stop the state machine, clean up its pins, restart it
     *  and reload its base -- and for all of that time, 2 to 30 us, nothing
     *  asserted ROMDIS, so the CPC's internal BASIC ROM answered at &C000.
     *
     *  The firmware re-selects the current ROM constantly: every far call and
     *  every event routine that lands back in it writes &DFxx first. A disc
     *  ROM is the worst case, because it stays selected for long stretches
     *  with interrupts enabled and keeps its own ticker events -- AMSDOS's
     *  motor-off timeout among them. A Z80 that resumed fetching AMSDOS
     *  inside that window got BASIC's bytes instead, which is a crash with
     *  dots on the screen, and both disc ROMs did exactly that just after
     *  their first sector.
     *
     *  `active` is the only record of what the state machine is pointed at,
     *  and nothing else writes it -- ld_rom_init() and this function -- so
     *  "the same slot" here means the same image, already being served. */
    if (found >= 0 && found == active) {
        sel_reselects++;
        return;
    }
    active = found;

    /*  Selected in hardware already, if the fast select is on: only the books
     *  above were ours to keep. */
    if (ld_rom_hw_applies_selects() && !remapping) return;

    /* Repointing rather than gating: when no slot matches, the state machine
       is stopped, so nothing can reach the data bus or ROMDIS by accident. */
    ld_rom_point_at(active >= 0 ? ld_rom_image((unsigned)active) : 0);
}

int LS4_HOT(ld_rom_active_slot)(void) { return active; }
