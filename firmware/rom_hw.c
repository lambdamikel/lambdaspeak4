/* Expansion-ROM emulation, the hardware half.  LambdaSpeak 4, GPL-3.
 *
 * Images are kept in flash just below the LambdaDrum sample store, so they
 * survive a power cycle, and served from a 128 KB SRAM mirror. Slots are 16 KB
 * and 16 KB-aligned, which the PIO program depends on: it builds a complete
 * pointer by shifting the address in underneath a preloaded base, and that
 * only works if the base's low 14 bits are zero.
 *
 * The response path is PIO -> DMA -> PIO and never touches a core, because a
 * Z80 memory cycle is about 500 ns on a CPC, whose gate array stretches
 * every memory cycle to four T-states, and both cores here are committed.
 *
 * In service on a CPC 464 and a 6128: eight slots, ROM selects applied in the
 * bus write interrupt. ROM_HW_CPU_LOOP compiles a plainly-correct CPU
 * responder instead, for checking an image without the DMA chain -- but it is
 * too slow for a live CPC, which it hangs (see the 2026-10-16 blog post in
 * docs/blog/), so it is for the bench only.
 */
#include "hangrec.h"
#include <string.h>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "hardware/pio.h"
#include "hardware/dma.h"
#include <stdio.h>
#include "rom_emu.h"
#include "lambdadrum.h"
#include "rom_emu.pio.h"
#include "cpc_bus.h"

#define ROM_ROMEN_PIN   28      /* CPC pin 42, active low                    */
#define ROM_ROMDIS_PIN  29      /* CPC pin 43, active high                   */
#define ROM_A15_PIN     23      /* the JMP pin: upper ROM or lower           */
#define ROM_D0_PIN       0      /* shared with cpc_bus */
#define ROM_A0_PIN       8
#define ROM_DIR_PIN     27      /* U1's direction, shared with cpc_bus       */

/* Below the sample store, which takes the top 128 KB. */
#define ROM_FLASH_OFFSET (PICO_FLASH_SIZE_BYTES - LD_STORE_BYTES \
                          - (ROM_SLOTS * ROM_SIZE))

/* One sector below the images, for the slot-to-ROM-number map. It has to
   persist: the CPC only looks for expansion ROMs during its boot ROM walk,
   so an assignment that did not survive a power cycle would mean the ROM
   was never found. */
#define ROM_CFG_OFFSET (ROM_FLASH_OFFSET - FLASH_SECTOR_SIZE)
#define ROM_CFG_MAGIC  0x4C533452u      /* "LS4R" */

typedef struct {
    uint32_t magic;
    uint8_t  number[ROM_SLOTS];
} rom_cfg_t;

/* The images are mirrored into SRAM and served from there, not from flash.

   Flash would have been fine on its own -- but DECtalk executes from flash
   too, and a ROM read that missed the 32 KB XIP cache would turn into a QSPI
   line fill of several hundred nanoseconds, on top of the ~220 ns the PIO and
   DMA path already costs. Against a CPC budget of roughly 500 ns that is the
   difference between comfortable and intermittent, and "intermittent" is the
   worst failure mode a ROM board can have.

   From SRAM the whole path is about 240 ns and, more importantly, it does not
   vary: no cache, no QSPI, and no competing with core 1's instruction
   fetches. It also means ROM reads keep working during a sample upload, when
   XIP is disabled and both cores are parked but the DMA still runs.

   16 KB alignment is required, not cosmetic: the PIO builds its pointer by
   shifting the address in underneath a base whose low 14 bits must be zero. */
static uint8_t rom_ram[ROM_SLOTS][ROM_SIZE] __attribute__((aligned(ROM_SIZE)));

/* pio0, with the I/O read responders: both drive DIR and a GPIO has one
 * owner. The write watcher moved to pio2 to make the room. */
static PIO      rom_pio = pio0;
static uint     rom_sm;
static uint     rom_offset;         /* where the program was loaded */
static int      ch_addr = -1, ch_data = -1;

const uint8_t *__not_in_flash_func(ld_rom_image)(unsigned s)
{
    return rom_ram[s % ROM_SLOTS];
}

/* Flash holds the images across a power cycle; SRAM is what the bus reads. */
static void rom_mirror(unsigned s)
{
    memcpy(rom_ram[s % ROM_SLOTS],
           (const uint8_t *)(XIP_BASE + ROM_FLASH_OFFSET + (s % ROM_SLOTS) * ROM_SIZE),
           ROM_SIZE);
}

/*  Which slots hold bytes that are not in flash yet, and how far through the
 *  one being written we are. A slot is exactly four sectors and both the
 *  region and the slot size are sector-aligned, so there is no
 *  read-modify-write to do: the SRAM image IS the sector contents. */
static uint8_t  rom_dirty;
static unsigned rom_next_sec;

int ld_rom_writable(unsigned s)
{
    return s < ROM_SLOTS && (int)s != ld_rom_active_slot();
}

void ld_rom_write(unsigned s, uint32_t off, const uint8_t *d, uint32_t n)
{
    if (s >= ROM_SLOTS || off >= ROM_SIZE) return;
    if (off + n > ROM_SIZE) n = ROM_SIZE - off;
    rom_trace_release_slot(s);          /* the trace may be borrowing it */

    /*  Straight into the image the bus reads. The old version went to flash
     *  instead, a sector at a time as the bytes arrived -- 32 erases during a
     *  16 KB |ROMUP, each parking both cores, while the CPC sat in the
     *  transfer loop fetching it from this card. It also stopped the ROM
     *  state machine for the duration "because answering a read mid-erase is
     *  impossible anyway", which was wrong and is the reason it was ever
     *  needed: the bus reads SRAM, and the DMA that serves it touches no
     *  flash, which is what rom_ram exists for.
     *
     *  Writing SRAM first also means the new ROM is live immediately, before
     *  anything has been committed. */
    memcpy(rom_ram[s % ROM_SLOTS] + off, d, n);
    rom_dirty |= (uint8_t)(1u << s);

    /*  And emphatically NOT ld_rom_select(0xFF) any more.
     *
     *  The old code ended with it, to "force a re-evaluation of the mapping"
     *  after rom_mirror() replaced the SRAM contents. But select(&FF) sets
     *  active = -1, which is the card deselecting whatever ROM it is serving
     *  -- and ld_rom_write() is called once per 512-byte page, so a |ROMUP
     *  from the CPC would have unplugged its own ROM thirty-two times over,
     *  crashing before any flash was even touched. The same shape as
     *  LambdaDrum's channel 255, echo mode's &FF, and the reset at the end of
     *  the drum escape: four places that answered "leave this mode" by
     *  pulling the ROM out from under the caller.
     *
     *  Nothing needs re-evaluating. The DMA reads rom_ram[s] through a
     *  pointer that does not move, so new contents are live the moment they
     *  are memcpy'd. Only a change to the ROM NUMBER map alters the mapping,
     *  and ld_rom_set_number() handles that. */
}

/*  The slot -> ROM number map, waiting to be written. See ld_rom_save_numbers. */
static uint8_t numbers_dirty;
static uint8_t numbers_pending[ROM_SLOTS];
static void numbers_write(void);

int ld_rom_commit_pending(void) { return rom_dirty != 0u || numbers_dirty; }

void ld_rom_commit(void)
{
    unsigned s;
    uint32_t at, ints;

    if (numbers_dirty) { numbers_write(); return; }   /* first: one sector */

    for (s = 0; s < ROM_SLOTS; s++) if (rom_dirty & (1u << s)) break;
    if (s == ROM_SLOTS) return;

    at = ROM_FLASH_OFFSET + s * ROM_SIZE + rom_next_sec * FLASH_SECTOR_SIZE;

    /* Neither core may execute from flash, and DECtalk is on core 1. The ROM
       state machine keeps running: it is fed from SRAM by DMA. */
    multicore_lockout_start_blocking();
    ints = save_and_disable_interrupts();
    flash_range_erase(at, FLASH_SECTOR_SIZE);
    flash_range_program(at, rom_ram[s] + rom_next_sec * FLASH_SECTOR_SIZE,
                        FLASH_SECTOR_SIZE);
    restore_interrupts(ints);
    multicore_lockout_end_blocking();
    hangrec_main_hb++;      /* a flash write is progress: see hangrec.c */

    if (++rom_next_sec >= ROM_SIZE / FLASH_SECTOR_SIZE) {
        rom_next_sec = 0;
        rom_dirty &= (uint8_t)~(1u << s);
    }
}

void ld_rom_load_numbers(uint8_t *numbers)
{
    const rom_cfg_t *cfg = (const rom_cfg_t *)(XIP_BASE + ROM_CFG_OFFSET);
    unsigned s;

    if (cfg->magic == ROM_CFG_MAGIC) {
        for (s = 0; s < ROM_SLOTS; s++) numbers[s] = cfg->number[s];
        return;
    }
    /* Erased flash reads 0xFF, which is ROM_NUM_NONE anyway, but be explicit
       rather than rely on the two constants staying equal. */
    for (s = 0; s < ROM_SLOTS; s++) numbers[s] = ROM_NUM_NONE;
}

/*  **Deferred, like a ROM image.** The map is live the moment
 *  ld_rom_set_number() changes it in SRAM; this only queues the copy in
 *  flash, and the main loop writes it through the same gate as a ROM image
 *  (ld_rom_commit: the CPC has not touched the card for 250 ms, no speech).
 *
 *  It used to erase on the spot, with every interrupt off and the ROM state
 *  machine stopped -- fine from the console with the CPC off, but |ROMNUM
 *  and the &D0 slot command arrive from the CPC while it is running the
 *  LSAI ROM out of this card, and it went on fetching from a card that had
 *  stopped answering for the length of a sector erase. |DDI1 and |VORTEX
 *  (2026-11-13) renumber slots that way and then reset the CPC, so the map
 *  must be right in SRAM at once and in flash before long -- not both
 *  inside the RSX's next instruction fetch. */
void ld_rom_save_numbers(const uint8_t *numbers)
{
    memcpy(numbers_pending, numbers, ROM_SLOTS);
    numbers_dirty = 1;
}

static void numbers_write(void)
{
    static uint8_t sec[FLASH_SECTOR_SIZE];
    rom_cfg_t *cfg = (rom_cfg_t *)sec;
    uint32_t   ints;
    unsigned   s;

    memset(sec, 0xFF, sizeof sec);
    cfg->magic = ROM_CFG_MAGIC;
    for (s = 0; s < ROM_SLOTS; s++) cfg->number[s] = numbers_pending[s];
    numbers_dirty = 0;

    /*  The ROM state machine keeps running, as for an image: it is fed from
        SRAM by DMA, and the map it serves by is already the new one. */
    multicore_lockout_start_blocking();
    ints = save_and_disable_interrupts();
    flash_range_erase(ROM_CFG_OFFSET, FLASH_SECTOR_SIZE);
    flash_range_program(ROM_CFG_OFFSET, sec, FLASH_SECTOR_SIZE);
    restore_interrupts(ints);
    multicore_lockout_end_blocking();
    hangrec_main_hb++;      /* a flash write is progress: see hangrec.c */
}

/* Called whenever the selected slot changes. Stopping the machine when no
   slot matches is what keeps this card off the bus while another card's ROM
   is being read -- there is no other gate. */
/*  pio_sm_set_pins_with_mask() and pio_sm_set_pindirs_with_mask(), copied
 *  from the SDK (hardware_pio/pio.c, BSD-3) so they can run from SRAM.
 *
 *  ld_rom_point_at() is called from the bus watcher's interrupt on every ROM
 *  select, and the SDK's versions live in flash. Together with the rest of
 *  the select path that measured 2 to 30 us per select -- during which the
 *  card is still answering for the previous ROM -- against a CPC that fetches
 *  from the new one about 15 us after the OUT.
 *
 *  Same logic, pin for pin: one SET per pin with the SM's pinctrl borrowed
 *  and put back. `dirs` picks SET PINDIRS over SET PINS. */
static void __not_in_flash_func(rom_sm_set_masked)(uint32_t values,
                                                   uint32_t mask, bool dirs)
{
#if PICO_PIO_USE_GPIO_BASE
    const uint gb = pio_get_gpio_base(rom_pio);
    values >>= gb;
    mask   >>= gb;
#endif
    const uint32_t pinctrl_saved  = rom_pio->sm[rom_sm].pinctrl;
    const uint32_t execctrl_saved = rom_pio->sm[rom_sm].execctrl;
    hw_clear_bits(&rom_pio->sm[rom_sm].execctrl,
                  1u << PIO_SM0_EXECCTRL_OUT_STICKY_LSB);
    while (mask) {
        const uint base = (uint)__builtin_ctz(mask);
        rom_pio->sm[rom_sm].pinctrl =
                (1u << PIO_SM0_PINCTRL_SET_COUNT_LSB) |
                (base << PIO_SM0_PINCTRL_SET_BASE_LSB);
        pio_sm_exec(rom_pio, rom_sm,
                    pio_encode_set(dirs ? pio_pindirs : pio_pins,
                                   (values >> base) & 0x1u));
        mask &= mask - 1;
    }
    rom_pio->sm[rom_sm].pinctrl  = pinctrl_saved;
    rom_pio->sm[rom_sm].execctrl = execctrl_saved;
}

/*  ---- the two ways a select is applied ---------------------------------
 *
 *  rom_read builds its pointer from Y, which holds SRAM's base >> 18 and
 *  never changes, and X, the selected slot's 16 KB index into SRAM -- or 0,
 *  which its `jmp !x` gate reads as "no slot of ours". See rom_emu.pio,
 *  option 4.
 *
 *  INTERRUPT (the default, and all there was until 2026-11-17): the bus
 *  watcher's interrupt calls ld_rom_select(), which lands here. The state
 *  machine is stopped, its pins put back, restarted at the top with X set,
 *  and started -- or left stopped for no slot. 1-3 us once the interrupt has
 *  the word, which the CPC firmware never notices and FutureOS does.
 *
 *  FAST: rom_select on pio2 sees the select in hardware and two DMA channels
 *  write one `set x, n` into this state machine's INSTR register, about
 *  0.15 us after /WR rises. The state machine is never stopped, so nothing
 *  else here touches it; the interrupt still keeps the books
 *  (ld_rom_select, `active`, the counters) but leaves the hardware alone.
 *  Console `QS` switches between them. */
#define ROM_Y_BASE (SRAM_BASE >> 18)    /* 0x800: see rom_emu.pio */

static volatile uint8_t rom_fast;       /* 1: rom_select + DMA apply selects */

/*  A slot's 16 KB index into SRAM, 1-15, or 0 if rom_read cannot reach it:
 *  four bits of X, and 0 is the gate. rom_ram sits at 0x2000C000, so the
 *  slots are 3 to 10; rom_hw_init() checks, because a linker that moved it
 *  past 0x2003C000 would make every slot silent. */
static uint32_t __not_in_flash_func(rom_index)(const uint8_t *image)
{
    const uintptr_t a = (uintptr_t)image;
    if (!image || a < SRAM_BASE || (a & (ROM_SIZE - 1u))) return 0u;
    const uintptr_t i = (a - SRAM_BASE) >> 14;
    return (i >= 1u && i <= 15u) ? (uint32_t)i : 0u;
}

/*  Stop the state machine and put its pins back.
 *
 *  A disabled state machine stops at whatever instruction it was on, and
 *  this one is disabled from the CPC's point of view -- at a moment of the
 *  Z80's choosing, not ours. It can therefore be stopped halfway through
 *  answering a read, with the data pins driven and ROMDIS asserted by the
 *  side-set. Both have to be put back by hand, or the card sits on the CPC's
 *  data bus while deselected. */
static void __not_in_flash_func(rom_sm_stop)(void)
{
    pio_sm_set_enabled(rom_pio, rom_sm, false);
    rom_sm_set_masked(0u, 0xFFu << ROM_D0_PIN, true);
    /* Stopped mid-answer, the side-set may have left ROMDIS asserted. */
    rom_sm_set_masked(1u << ROM_DIR_PIN,
                      (1u << ROM_ROMDIS_PIN) | (1u << ROM_DIR_PIN), false);
    pio_sm_exec(rom_pio, rom_sm, pio_encode_set(pio_x, 0));
}

/*  Start it from the top with X = idx (0: running, but gated off).
 *
 *  It RESUMES from where it stopped, which is the bug that made this answer
 *  the first read after a select and then miss the rest: the next select
 *  restarted it halfway down the program, at `pull block` with an empty FIFO
 *  or at `out pins` with stale data. The console counted it exactly -- five
 *  upper-ROM reads asked of us, two bytes served. So put the program counter
 *  back to the wrap target, and restart the machine to clear its shift
 *  counters with it. */
static void __not_in_flash_func(rom_sm_start)(uint32_t idx)
{
    pio_sm_clear_fifos(rom_pio, rom_sm);
    pio_sm_restart(rom_pio, rom_sm);
    pio_sm_exec(rom_pio, rom_sm,
                pio_encode_jmp(rom_offset + rom_read_wrap_target));
    pio_sm_put_blocking(rom_pio, rom_sm, ROM_Y_BASE);
    pio_sm_exec(rom_pio, rom_sm, pio_encode_pull(false, true));
    pio_sm_exec(rom_pio, rom_sm, pio_encode_mov(pio_y, pio_osr));
    pio_sm_exec(rom_pio, rom_sm, pio_encode_set(pio_x, idx));
    pio_sm_set_enabled(rom_pio, rom_sm, true);
}

void __not_in_flash_func(ld_rom_point_at)(const uint8_t *image)
{
    const uint32_t idx = rom_index(image);
    if (rom_fast) {
        /*  The mapping changed under a running machine (a renumbering,
         *  |DDI1, an upload's slot coming back): the same one write the DMA
         *  would have made. */
        pio_sm_exec(rom_pio, rom_sm, pio_encode_set(pio_x, idx));
        return;
    }
    rom_sm_stop();
    if (idx) rom_sm_start(idx);
}

int __not_in_flash_func(ld_rom_hw_applies_selects)(void) { return rom_fast; }

/*  ---- the fast select ----------------------------------------------------
 *
 *  fast_tab[n] is the instruction that selecting ROM n must execute: `set x,
 *  index` for the slot answering to n, `set x, 0` for anything else. 1 KB,
 *  1 KB-aligned, because rom_select builds &fast_tab[n] by shifting n in
 *  under the table's address >> 10. Rebuilt whenever a ROM number changes;
 *  each entry is one aligned word, so the DMA never sees half of one. */
static uint32_t fast_tab[256] __attribute__((aligned(1024)));
static PIO      sel_pio = pio2;
#define SEL_SM  1u          /* beside the write watcher, cpc_bus.c's SM 0 */
#define SEL_WR_PIN 26u      /* /WR: rom_select's jmp pin */
static uint     sel_offset;     /* where rom_select was loaded */
static int      ch_sel = -1, ch_set = -1;
static uint8_t  fast_ok, sel_started;        /* set up, and rom_ram is where X can reach */

static void fast_table_build(void)
{
    for (unsigned n = 0; n < 256u; n++) {
        uint32_t idx = 0;
        /*  The same match ld_rom_select() makes: the first slot with the
         *  number, never 255, and never 7 on a 664/6128 (its AMSDOS answers
         *  7 whatever ROMDIS says -- see rom_emu.c). */
        if (n != ROM_NUM_NONE
#ifdef LS4_CPC_664_6128
            && n != 7u
#endif
           ) {
            for (unsigned s = 0; s < ROM_SLOTS; s++)
                if (ld_rom_number(s) == n) {
                    idx = rom_index(ld_rom_image(s));
                    break;
                }
        }
        fast_tab[n] = pio_encode_set(pio_x, idx);
    }
}

/*  From rom_emu.c, whenever the map changes. */
void ld_rom_numbers_changed(const uint8_t *numbers)
{
    (void)numbers;
    fast_table_build();
}

static void fast_setup(void)
{
    for (unsigned s = 0; s < ROM_SLOTS; s++)
        if (!rom_index(ld_rom_image(s))) {
            printf("rom: slot %u's image at %08x is out of rom_read's reach "
                   "-- ROMs will not answer\n", s,
                   (unsigned)(uintptr_t)ld_rom_image(s));
            return;
        }

    const uint off = pio_add_program(sel_pio, &rom_select_program);
    sel_offset = off;
    pio_sm_claim(sel_pio, SEL_SM);
    pio_sm_config c = rom_select_program_get_default_config(off);
    sm_config_set_in_pins(&c, ROM_D0_PIN);          /* D0 up: the lot */
    sm_config_set_in_pin_count(&c, 32);
    sm_config_set_jmp_pin(&c, SEL_WR_PIN);
    sm_config_set_in_shift(&c, false, false, 32);   /* left: n under the base */
    sm_config_set_out_shift(&c, true, false, 32);   /* right: D0 comes out first */
    pio_sm_init(sel_pio, SEL_SM, off, &c);
    pio_sm_put_blocking(sel_pio, SEL_SM, (uint32_t)(uintptr_t)fast_tab >> 10);
    pio_sm_exec(sel_pio, SEL_SM, pio_encode_pull(false, true));
    pio_sm_exec(sel_pio, SEL_SM, pio_encode_mov(pio_x, pio_osr));

    /*  The pointer out of rom_select, into ch_set's read-address trigger:
     *  that aims ch_set at fast_tab[n] and starts it, and ch_set copies the
     *  word into rom_read's INSTR register. The same pair of modes as the
     *  byte path's ch_addr/ch_data, for the same reason: ch_sel re-arms
     *  itself and waits on the FIFO; ch_set is re-armed by being triggered. */
    ch_sel = dma_claim_unused_channel(true);
    ch_set = dma_claim_unused_channel(true);
    dma_channel_config a = dma_channel_get_default_config((uint)ch_sel);
    channel_config_set_transfer_data_size(&a, DMA_SIZE_32);
    channel_config_set_read_increment(&a, false);
    channel_config_set_write_increment(&a, false);
    channel_config_set_dreq(&a, pio_get_dreq(sel_pio, SEL_SM, false));
    channel_config_set_high_priority(&a, true);
    dma_channel_configure((uint)ch_sel, &a,
        &dma_hw->ch[ch_set].al3_read_addr_trig, &sel_pio->rxf[SEL_SM],
        dma_encode_transfer_count_with_self_trigger(1), false);

    dma_channel_config b = dma_channel_get_default_config((uint)ch_set);
    channel_config_set_transfer_data_size(&b, DMA_SIZE_32);
    channel_config_set_read_increment(&b, false);
    channel_config_set_write_increment(&b, false);
    channel_config_set_high_priority(&b, true);
    dma_channel_configure((uint)ch_set, &b,
        &rom_pio->sm[rom_sm].instr, NULL, 1, false);

    fast_table_build();
    fast_ok = 1;
}

void ld_rom_fast_select(int on)
{
    on = on ? 1 : 0;
    if (on && !fast_ok) {
        puts("rom: the fast select is not available (see the boot log)");
        return;
    }
    if (on == rom_fast) return;

    /*  With this core's interrupts off, so the bus watcher cannot apply a
     *  select halfway through the handover. A select the CPC makes meanwhile
     *  is applied by the DMA once it is running, and booked by the
     *  interrupt afterwards. */
    const uint32_t irq = save_and_disable_interrupts();
    const int a = ld_rom_active_slot();
    const uint8_t *img = a >= 0 ? ld_rom_image((unsigned)a) : 0;
    if (on) {
        fast_table_build();
        rom_sm_stop();
        rom_sm_start(rom_index(img));     /* runs from now on, gated by X */
        pio_sm_clear_fifos(sel_pio, SEL_SM);
        pio_sm_restart(sel_pio, SEL_SM);
        pio_sm_exec(sel_pio, SEL_SM,
                    pio_encode_jmp(sel_offset + rom_select_wrap_target));
        rom_fast = 1;
        /*  Started once, then paused and resumed through EN: ch_sel
         *  re-triggers itself, and aborting such a channel can hang -- see
         *  msr_feed_stop() in cpc_bus.c. */
        hw_set_bits(&dma_hw->ch[ch_sel].al1_ctrl, DMA_CH0_CTRL_TRIG_EN_BITS);
        if (!sel_started || !dma_channel_is_busy((uint)ch_sel)) {
            sel_started = 1;            /* idle after a pause: wake it */
            dma_channel_start((uint)ch_sel);
        }
        pio_sm_set_enabled(sel_pio, SEL_SM, true);
    } else {
        pio_sm_set_enabled(sel_pio, SEL_SM, false);
        hw_clear_bits(&dma_hw->ch[ch_sel].al1_ctrl, DMA_CH0_CTRL_TRIG_EN_BITS);
        busy_wait_at_least_cycles(32);   /* a set already on its way lands */
        rom_fast = 0;
        ld_rom_point_at(img);             /* the interrupt's way, from here */
    }
    restore_interrupts(irq);
}

int ld_rom_fast_select_on(void) { return rom_fast; }

/* Bytes the DMA chain has handed to the CPC. */
static volatile uint32_t rom_served;

/*  Read by flashdisc.c: if this is moving, the CPC is running code out of one
 *  of our ROMs, and an erase now would corrupt what it fetches. */
uint32_t ld_rom_served_count(void) { return rom_served; }

/* The addresses the DMA chain actually fetched from, which is the one
 * thing that says whether the pointer the PIO builds is right. The CPC
 * reads &C000 first, so the first entry of a probe should be the image base
 * exactly; anything else and the arithmetic in rom_emu.pio is wrong. With
 * read_increment off, read_addr still holds the address it used. */
#define SERVED_N 12
static volatile uint32_t served_at[SERVED_N];
static volatile unsigned served_i;

/*  ---- an execution trace, from the card's side of the bus -------------
 *
 *  Every byte the CPC fetches from one of our ROMs passes through the DMA
 *  chain, so the chain's read address IS the Z80's program counter whenever
 *  it is running from that ROM. That is a free instruction trace. Interleaved
 *  with it, from the bus watcher's interrupt: ROM selects, gate-array ROM
 *  enables, controller writes, and interrupt acknowledges -- which reach the
 *  watcher as an /IORQ cycle without /WR, carrying the interrupted PC as
 *  their address.
 *
 *  It exists because a disc ROM dies right after its first sector on this
 *  card, with any ROM, any directory and a controller that matches the real
 *  one byte for byte, and twelve addresses was not enough to see why.
 *
 *  Armed at boot. Triggered by the end of the first READ DATA result phase;
 *  keeps about FT_N - FT_POST fetches before that and FT_POST after, then
 *  freezes. It also freezes if the CPC re-reads &C000 after the trigger (a
 *  reset is walking the ROMs again and would overwrite the crash), or if 512
 *  events go by without a single fetch from us (the machine has left our ROM
 *  for good). `Y` dumps it; `Z` re-arms it.
 *
 *  Limits worth knowing. The slot is kept in two bits, so slots 4-7 alias
 *  0-3. And a fetch is recorded by an interrupt per byte, so fetches that
 *  complete while that interrupt is held off -- by the watcher, which has
 *  priority over it -- coalesce into one and the earlier ones are lost. The
 *  trace has gaps; it does not have lies. */
#define FT_N    8192u                   /* fetches, a power of two */
#define FT_POST 6144u                   /* how many to keep after the trigger */
#define EV_N    1024u                   /* events, a power of two */
typedef struct { uint32_t at, us; uint16_t addr; uint8_t data, kind; } rt_ev_t;
/*  BORROWED, not allocated. Static buffers come out of the gap the heap
 *  lives in, and malloc() was worse: the card PANICKED, "Out of memory" --
 *  the SDK's allocator panics rather than return NULL, and DECtalk had
 *  already taken nearly all of the heap.
 *
 *  So the trace uses the SRAM of two SILENT ROM slots, 16 KB each, exactly
 *  what the two logs need. A silent slot is never read by the bus, its image
 *  is safe in flash, and a reboot mirrors it back. If anything writes or
 *  renumbers a borrowed slot, the trace lets go first and restores it --
 *  see rom_trace_release_slot(). */
static uint16_t *rt_fetch;              /* (slot & 3) << 14 | offset */
static rt_ev_t  *rt_ev;
static uint8_t   rt_borrow[2] = { 0xFFu, 0xFFu };
_Static_assert(FT_N * sizeof(uint16_t) <= ROM_SIZE, "fetch log fits a slot");
_Static_assert(EV_N * sizeof(rt_ev_t)  <= ROM_SIZE, "event log fits a slot");
static volatile uint32_t rt_n, rt_ev_n, rt_trig, rt_trig_us;
static volatile uint32_t rt_quiet, rt_quiet_at;
static volatile uint8_t  rt_trig_set, rt_frozen;   /* 1 count, 2 reset, 3 quiet */
/*  Free-running ('z'): no trigger, so nothing freezes the logs, and a dump
 *  shows the LAST 8192 fetches and 1024 events. For a hang: the CPC leaves
 *  our ROMs, the fetch log stops where it left them, and the events go on
 *  logging the interrupt acknowledges -- whose address is the PC it is
 *  spinning at. Dump it while the CPC is still hung; a reset overwrites it. */
static volatile uint8_t  rt_free;

/*  Once per byte served -- a quarter of a million a second while the CPC runs
 *  from one of our ROMs -- so not from flash. */
static void __isr __not_in_flash_func(rom_dma_isr)(void)
{
    dma_hw->ints1 = 1u << ch_data;
    const uint32_t ra = dma_hw->ch[ch_data].read_addr;
    served_at[served_i % SERVED_N] = ra;
    served_i++;
    rom_served++;
    if (!rt_frozen && rt_fetch) {
        const uint32_t off = ra - (uint32_t)(uintptr_t)rom_ram[0];
        rt_fetch[rt_n & (FT_N - 1u)] =
            (uint16_t)((((off >> 14) & 3u) << 14) | (off & 0x3FFFu));
        rt_n++;
        if (rt_trig_set) {
            if ((off & 0x3FFFu) == 0 && rt_n - rt_trig > 16u) rt_frozen = 2;
            else if (rt_n - rt_trig >= FT_POST)               rt_frozen = 1;
        }
    }
}

void __not_in_flash_func(rom_trace_event)(uint8_t kind, uint16_t addr, uint8_t data)
{
    if (rt_frozen || !rt_ev) return;
    const uint32_t n = rt_n;
    if (rt_trig_set) {
        if (n == rt_quiet_at) {
            if (++rt_quiet > 512u) { rt_frozen = 3; return; }
        } else {
            rt_quiet_at = n;
            rt_quiet = 0;
        }
    }
    rt_ev_t *e = &rt_ev[rt_ev_n & (EV_N - 1u)];
    e->at = n; e->us = time_us_32(); e->addr = addr; e->data = data; e->kind = kind;
    rt_ev_n++;
}

/*  From the main loop, which both writers can interrupt -- hence the mask. */
void rom_trace_trigger(void)
{
    if (rt_trig_set || rt_free) return;
    const uint32_t irq = save_and_disable_interrupts();
    rt_trig = rt_n;
    rt_trig_us = time_us_32();
    rt_trig_set = 1;
    rt_quiet_at = rt_n;
    rt_quiet = 0;
    rom_trace_event('T', 0, 0);
    restore_interrupts(irq);
}

static int slot_is_blank(unsigned s)
{
    const uint8_t *p = rom_ram[s];
    for (unsigned i = 0; i < ROM_SIZE; i++) if (p[i] != 0xFFu) return 0;
    return 1;
}

int rom_trace_borrows(unsigned s)
{
    return rt_fetch && (s == rt_borrow[0] || s == rt_borrow[1]);
}

/*  From the GO command: borrow two silent slots and arm. Blank slots first,
 *  so the ones holding somebody's ROM are only used if they must be. */
void rom_trace_init(void)
{
    if (rt_fetch) return;
    unsigned got = 0;
    for (int pass = 0; pass < 2 && got < 2; pass++)
        for (unsigned s = ROM_SLOTS; s-- > 0 && got < 2; ) {
            /*  Silent -- or, on a 664/6128, numbered 7, which this build
                never answers (fast_table_build(), rom_emu.c): the bus can
                never read that slot's SRAM either. */
            const uint8_t num = ld_rom_number(s);
            if (num != ROM_NUM_NONE
#ifdef LS4_CPC_664_6128
                && num != 7u
#endif
               ) continue;
            if (rom_dirty & (1u << s)) continue;
            if ((int)s == ld_rom_active_slot()) continue;
            if (got && rt_borrow[0] == s) continue;
            if (pass == 0 && !slot_is_blank(s)) continue;
            rt_borrow[got++] = (uint8_t)s;
        }
    if (got < 2) {
        rt_borrow[0] = rt_borrow[1] = 0xFFu;
        puts("rom trace: needs two silent ROM slots to borrow -- disabled");
        return;
    }
    const uint32_t irq = save_and_disable_interrupts();
    rt_ev    = (rt_ev_t *)(void *)rom_ram[rt_borrow[1]];
    rt_fetch = (uint16_t *)(void *)rom_ram[rt_borrow[0]];
    restore_interrupts(irq);
    printf("rom trace: using the SRAM of silent slots %u and %u "
           "(their flash copies are untouched)\n", rt_borrow[0], rt_borrow[1]);
    rom_trace_arm();
}

/*  Before anything writes or renumbers slot s: if the trace has it, give
 *  both slots back and put their images back from flash. */
void rom_trace_release_slot(unsigned s)
{
    if (!rom_trace_borrows(s)) return;
    const uint32_t irq = save_and_disable_interrupts();
    rt_fetch = 0;
    rt_ev = 0;
    restore_interrupts(irq);
    rom_mirror(rt_borrow[0]);
    rom_mirror(rt_borrow[1]);
    printf("rom trace: slot %u is wanted -- trace stopped, slots %u and %u "
           "restored from flash\n", s, rt_borrow[0], rt_borrow[1]);
    rt_borrow[0] = rt_borrow[1] = 0xFFu;
}

/*  rom_emu.c calls this before it renumbers a slot. */
void ld_rom_slot_touched(unsigned s) { rom_trace_release_slot(s); }

void rom_trace_arm(void)
{
    const uint32_t irq = save_and_disable_interrupts();
    rt_n = rt_ev_n = 0;
    rt_trig = rt_trig_us = 0;
    rt_trig_set = 0;
    rt_quiet = rt_quiet_at = 0;
    rt_frozen = 0;
    rt_free = 0;
    restore_interrupts(irq);
    puts("rom trace: re-armed -- triggers at the end of the next READ DATA");
}

/*  'z': start it, if GO has not, and let it run with no trigger. */
void rom_trace_free(void)
{
    if (!rt_fetch) rom_trace_init();
    if (!rt_fetch) return;              /* no slots to borrow: said so */
    rom_trace_arm();
    rt_free = 1;
    puts("rom trace: FREE-RUNNING -- no trigger; 'Y' shows the last 8192 "
         "fetches and 1024 events. Dump a hang before any reset.");
}

/*  Runs of consecutive fetches are printed as ranges, which is what makes
 *  8192 of them readable: straight-line code is one line, and every jump,
 *  call or data read starts another. Events go in between, at the fetch
 *  count they happened at. Format, one per line:
 *
 *      f <first index> <slot> <from>-<to> <count>
 *      e <index> <us since trigger> <kind> <addr> <data>
 */
void rom_trace_dump(void)
{
    if (!rt_fetch || !rt_ev) { puts("rom trace: not running -- arm GO first"); return; }
    static const char *why[] = { "still running", "full after the trigger",
                                 "the CPC re-read &C000 (reset)",
                                 "512 events with no fetch from us" };
    const uint32_t n = rt_n, en = rt_ev_n;
    const uint32_t first = n > FT_N ? n - FT_N : 0;
    const uint32_t efirst = en > EV_N ? en - EV_N : 0;
    printf("rom trace: %s; %u fetches logged, trigger at %u%s, %u events\n",
           why[rt_frozen & 3u], (unsigned)n, (unsigned)rt_trig,
           rt_free ? " (free-running: us are since boot)"
                   : rt_trig_set ? "" : " (NOT triggered)", (unsigned)en);
    uint32_t i = first, e = efirst;
    while (i < n || e < en) {
        /* events that happened before fetch i come first */
        while (e < en && (rt_ev[e & (EV_N - 1u)].at <= i || i >= n)) {
            const rt_ev_t *v = &rt_ev[e & (EV_N - 1u)];
            if (v->at >= first || i >= n)
                printf("e %u %ld %c %04x %02x\n", (unsigned)v->at,
                       (long)(int32_t)(v->us - rt_trig_us), v->kind,
                       v->addr, v->data);
            e++;
            cpc_bus_poll();
        }
        if (i >= n) break;
        const uint16_t a0 = rt_fetch[i & (FT_N - 1u)];
        uint32_t j = i + 1;
        while (j < n && rt_fetch[j & (FT_N - 1u)] ==
                        (uint16_t)(rt_fetch[(j - 1) & (FT_N - 1u)] + 1u)
               && !(e < en && rt_ev[e & (EV_N - 1u)].at <= j))
            j++;
        const uint16_t a1 = rt_fetch[(j - 1) & (FT_N - 1u)];
        printf("f %u %u %04x-%04x %u\n", (unsigned)i, (unsigned)(a0 >> 14),
               0xC000u | (a0 & 0x3FFFu), 0xC000u | (a1 & 0x3FFFu),
               (unsigned)(j - i));
        i = j;
        cpc_bus_poll();
    }
    puts("rom trace: end");
}

void rom_hw_debug(void)
{
    printf("  ROM select applied by: %s\n",
           rom_fast ? "PIO + DMA, in hardware ('QS' for the interrupt)"
           : fast_ok ? "the bus interrupt ('QS' for PIO + DMA)"
                     : "the bus interrupt (the fast select is unavailable)");
    printf("  rom SM: pc=%u  rx=%u  tx=%u   ROMDIS now %d\n",
           pio_sm_get_pc(rom_pio, rom_sm),
           pio_sm_get_rx_fifo_level(rom_pio, rom_sm),
           pio_sm_get_tx_fifo_level(rom_pio, rom_sm),
           gpio_get(ROM_ROMDIS_PIN));
    printf("  bytes the DMA chain has served to the CPC: %u\n",
           (unsigned)rom_served);
    {
        const uint8_t *base = ld_rom_image(0);
        printf("  slot 0 image sits at %08x, byte 0 is %02x\n",
               (unsigned)(uintptr_t)base, base[0]);
        printf("  addresses the DMA fetched (offset into the image):");
        const unsigned n = served_i < SERVED_N ? served_i : SERVED_N;
        for (unsigned k = 0; k < n; k++) {
            const uint32_t a = served_at[(served_i - n + k) % SERVED_N];
            printf(" %+ld", (long)(a - (uintptr_t)base));
        }
        puts(n ? "" : " none");
    }
}

void rom_hw_init(void)
{
    uint offset;
    pio_sm_config c;
    unsigned s;

    for (s = 0; s < ROM_SLOTS; s++) rom_mirror(s);

    offset = pio_add_program(rom_pio, &rom_read_program);
    rom_offset = offset;
    rom_sm = (uint)pio_claim_unused_sm(rom_pio, true);

    c = rom_read_program_get_default_config(offset);
    sm_config_set_in_pins(&c, ROM_A0_PIN);          /* A0-A13          */
    sm_config_set_out_pins(&c, ROM_D0_PIN, 8);      /* D0-D7           */
    sm_config_set_sideset_pins(&c, ROM_ROMDIS_PIN);
    sm_config_set_set_pins(&c, ROM_DIR_PIN, 1);     /* turns U1 round */
    /* IN shifts left so the address lands underneath the preloaded base. */
    sm_config_set_in_shift(&c, false, false, 32);
    sm_config_set_out_shift(&c, true, false, 32);

    /* ROMDIS belongs to the state machine, which asserts it on the first
     * instruction after `jmp pin` has established that this is an upper-ROM
     * read -- about 13 ns after /ROMEN falls, and only for the width of that
     * access. Driving it statically from here instead crashes the machine:
     * ROMDIS silences the internal ROM for whichever ROM is being read, and
     * the firmware executes from the lower one. See rom_emu.pio. */
    pio_gpio_init(rom_pio, ROM_ROMDIS_PIN);
    pio_sm_set_consecutive_pindirs(rom_pio, rom_sm, ROM_ROMDIS_PIN, 1, true);
    gpio_init(ROM_ROMEN_PIN);
    gpio_set_dir(ROM_ROMEN_PIN, GPIO_IN);
    /* A15 decides upper ROM from lower in a single JMP, which is why the
       board needs no decode gate. */
    sm_config_set_jmp_pin(&c, ROM_A15_PIN);

    pio_sm_init(rom_pio, rom_sm, offset, &c);
    /* Left stopped: nothing answers until a ROM number has been assigned. */

#ifndef ROM_HW_CPU_LOOP
    ch_addr = dma_claim_unused_channel(true);
    (void)rom_dma_isr;
    ch_data = dma_claim_unused_channel(true);

    /* Address out of the PIO, straight into the other channel's read-address
       trigger: writing that register both aims the second channel and starts
       it, so the two of them turn an address into a byte with no arithmetic
       and no CPU.
     
       THE TWO CHANNELS WANT DIFFERENT MODES, and giving both TRIGGER_SELF
       was the bug that made the first board serve exactly one byte.
     
       ch_addr does want it: nothing else triggers that channel, so it has to
       re-trigger itself and wait on the PIO's RX DREQ for the next pointer.
     
       ch_data must NOT have it. It is triggered by ch_addr writing its
       read-address, and on RP2350 a written TRANS_COUNT is a RELOAD value
       that is copied into the live counter on every trigger -- so a plain
       count of 1 already re-arms it, which is all it needs. With
       TRIGGER_SELF it re-triggered itself as well, and since read_increment
       is false it transferred the SAME byte again and again until the TX
       FIFO filled. The state machine then pulled stale bytes for every
       subsequent read, the CPC saw byte 0 repeated where the header should
       be, and rejected the ROM. The console showed it exactly: one byte
       served and tx=4. */
    {
        dma_channel_config a = dma_channel_get_default_config((uint)ch_addr);
        channel_config_set_transfer_data_size(&a, DMA_SIZE_32);
        channel_config_set_read_increment(&a, false);
        channel_config_set_write_increment(&a, false);
        channel_config_set_dreq(&a, pio_get_dreq(rom_pio, rom_sm, false));
        dma_channel_configure((uint)ch_addr, &a,
            &dma_hw->ch[ch_data].al3_read_addr_trig,
            &rom_pio->rxf[rom_sm],
            dma_encode_transfer_count_with_self_trigger(1), false);

        dma_channel_config d = dma_channel_get_default_config((uint)ch_data);
        channel_config_set_transfer_data_size(&d, DMA_SIZE_8);
        channel_config_set_read_increment(&d, false);
        channel_config_set_write_increment(&d, false);
        channel_config_set_dreq(&d, pio_get_dreq(rom_pio, rom_sm, true));
        dma_channel_configure((uint)ch_data, &d,
            &rom_pio->txf[rom_sm], NULL, 1, false);

        /* Count the bytes this chain actually serves. It is all hardware,
           so nothing otherwise knows whether it has ever fired -- and "the
           CPC rejects the ROM" has two completely different causes
           depending on whether the answer is zero or not. Reads only happen
           while one of our slots is selected, so the interrupt is rare.
           DMA_IRQ_1 because the audio mixer owns DMA_IRQ_0. */
        dma_channel_set_irq1_enabled((uint)ch_data, true);
        irq_set_exclusive_handler(DMA_IRQ_1, rom_dma_isr);
        irq_set_enabled(DMA_IRQ_1, true);

        dma_channel_start((uint)ch_addr);
    }
    fast_setup();           /* ready, and off: `QS` turns it on */
#endif
}

#ifdef ROM_HW_CPU_LOOP
/* Bench path: obviously correct, and too slow for a live CPC, which it hangs
   -- for checking the wiring and an image without the DMA chain, never with
   the card in a running machine. Call from the main loop. */
void rom_hw_poll(void)
{
    while (!pio_sm_is_rx_fifo_empty(rom_pio, rom_sm)) {
        uintptr_t p = (uintptr_t)pio_sm_get(rom_pio, rom_sm);
        pio_sm_put(rom_pio, rom_sm, *(const uint8_t *)p);
    }
}
#else
void rom_hw_poll(void) { }
#endif
