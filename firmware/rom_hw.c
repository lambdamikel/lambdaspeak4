/* Expansion-ROM emulation, the hardware half.  LambdaSpeak 4, GPL-3.
 *
 * Images live in flash just below the LambdaDrum sample store, so both
 * survive a power cycle and neither costs any RAM. Slots are 16 KB and
 * 16 KB-aligned, which the PIO program depends on: it builds a complete
 * pointer by shifting the address in underneath a preloaded base, and that
 * only works if the base's low 14 bits are zero.
 *
 * The response path is PIO -> DMA -> PIO and never touches a core, because a
 * Z80 memory cycle is about 500 ns on a CPC, whose gate array stretches
 * every memory cycle to four T-states, and both cores here are committed.
 *
 * NOT VERIFIED ON HARDWARE. The DMA chain below is the one piece of this
 * project that really needs a logic analyser rather than reasoning, so
 * ROM_HW_CPU_LOOP compiles a plainly-correct CPU responder instead, for
 * bring-up: it is the same protocol, slow enough to be wrong at full speed
 * but fast enough to prove the wiring and the image.
 */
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

const uint8_t *ld_rom_image(unsigned s)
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

int ld_rom_commit_pending(void) { return rom_dirty != 0u; }

void ld_rom_commit(void)
{
    unsigned s;
    uint32_t at, ints;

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

void ld_rom_save_numbers(const uint8_t *numbers)
{
    static uint8_t sec[FLASH_SECTOR_SIZE];
    rom_cfg_t *cfg = (rom_cfg_t *)sec;
    uint32_t   ints;
    unsigned   s;

    memset(sec, 0xFF, sizeof sec);
    cfg->magic = ROM_CFG_MAGIC;
    for (s = 0; s < ROM_SLOTS; s++) cfg->number[s] = numbers[s];

    pio_sm_set_enabled(rom_pio, rom_sm, false);
    multicore_lockout_start_blocking();
    ints = save_and_disable_interrupts();
    flash_range_erase(ROM_CFG_OFFSET, FLASH_SECTOR_SIZE);
    flash_range_program(ROM_CFG_OFFSET, sec, FLASH_SECTOR_SIZE);
    restore_interrupts(ints);
    multicore_lockout_end_blocking();
}

/* Called whenever the selected slot changes. Stopping the machine when no
   slot matches is what keeps this card off the bus while another card's ROM
   is being read -- there is no other gate. */
void ld_rom_point_at(const uint8_t *image)
{
    pio_sm_set_enabled(rom_pio, rom_sm, false);

    /* A disabled state machine stops at whatever instruction it was on, and
     * this one is disabled from the CPC's point of view -- at a moment of
     * the Z80's choosing, not ours. It can therefore be stopped halfway
     * through answering a read, with the data pins driven and ROMDIS
     * asserted by the side-set. Both have to be put back by hand, or the
     * card sits on the CPC's data bus while deselected. */
    pio_sm_set_pindirs_with_mask(rom_pio, rom_sm, 0u, 0xFFu << ROM_D0_PIN);

    /* Stopped mid-answer, the side-set may have left ROMDIS asserted. */
    pio_sm_set_pins_with_mask(rom_pio, rom_sm,
                              1u << ROM_DIR_PIN,
                              (1u << ROM_ROMDIS_PIN) | (1u << ROM_DIR_PIN));
    if (!image) return;

    /* And it RESUMES from where it stopped, which is the bug that made this
     * answer the first read after a select and then miss the rest: the next
     * select restarted it halfway down the program, at `pull block` with an
     * empty FIFO or at `out pins` with stale data. The console counted it
     * exactly -- five upper-ROM reads asked of us, two bytes served.
     *
     * So put the program counter back to the wrap target, and restart the
     * machine to clear its shift counters with it. */
    pio_sm_clear_fifos(rom_pio, rom_sm);
    pio_sm_restart(rom_pio, rom_sm);
    pio_sm_exec(rom_pio, rom_sm,
                pio_encode_jmp(rom_offset + rom_read_wrap_target));

    /* Y is the base shifted down by 14; the PIO shifts the address in under
       it to make a whole pointer. */
    pio_sm_put_blocking(rom_pio, rom_sm, ((uintptr_t)image) >> 14);
    pio_sm_exec(rom_pio, rom_sm, pio_encode_pull(false, true));
    pio_sm_exec(rom_pio, rom_sm, pio_encode_mov(pio_y, pio_osr));
    pio_sm_set_enabled(rom_pio, rom_sm, true);

}

/* Bytes the DMA chain has handed to the CPC. */
static volatile uint32_t rom_served;

/* The addresses the DMA chain actually fetched from, which is the one
 * thing that says whether the pointer the PIO builds is right. The CPC
 * reads &C000 first, so the first entry of a probe should be the image base
 * exactly; anything else and the arithmetic in rom_emu.pio is wrong. With
 * read_increment off, read_addr still holds the address it used. */
#define SERVED_N 12
static volatile uint32_t served_at[SERVED_N];
static volatile unsigned served_i;

static void __isr rom_dma_isr(void)
{
    dma_hw->ints1 = 1u << ch_data;
    served_at[served_i % SERVED_N] = dma_hw->ch[ch_data].read_addr;
    served_i++;
    rom_served++;
}

void rom_hw_debug(void)
{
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
#endif
}

#ifdef ROM_HW_CPU_LOOP
/* Bring-up path: obviously correct, certainly too slow at full CPC speed,
   but enough to prove the gate, the wiring and the image before trusting
   the DMA chain. Call from the main loop. */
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
