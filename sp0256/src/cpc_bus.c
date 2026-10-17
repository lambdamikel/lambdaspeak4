/* CPC expansion-bus interface. LambdaSpeak 4, GPL-3.
 *
 * NOT YET VERIFIED ON HARDWARE.
 *
 * Timing argument. The CPC's Gate Array stretches Z80 cycles onto 1 us
 * boundaries, so an I/O cycle gives roughly a microsecond -- 150 clocks at
 * 150 MHz -- between /RD falling and the data being sampled. The read state
 * machine spends eleven instructions getting from /RD low to a byte on the
 * bus, so the margin is large. It still wants a scope before anyone trusts it.
 *
 * Writes are easier again: the state machine captures them autonomously and
 * the CPU picks them out of the FIFO whenever it next looks.
 */
#include "cpc_bus.h"
#include "ls4_proto.h"
#include "rom_emu.h"
#include "hardware/pio.h"
#include "hardware/gpio.h"
#include "cpc_bus.pio.h"
#include "audio_mix.h"

/* The three addresses LambdaSpeak answers on: &FBEE and its &FAEE mirror for
 * the SSA-1, and &FBFE for the DK'tronics. One read state machine each. */
static const uint16_t ports[] = { 0xFBEE, 0xFAEE, 0xFBFE };
#define N_PORTS (sizeof ports / sizeof ports[0])

#define SM_WRITE 0
#define SM_READ0 1

static PIO pio = pio0;
static uint32_t write_count;

void cpc_bus_init(void)
{
    /* Inputs from the CPC. The control lines get pull-ups for the same reason
     * LambdaSpeak 3 needs R1/R2: with no CPC driving them -- on the bench, or
     * with the machine switched off -- three floating CMOS inputs would settle
     * somewhere and the state machines would capture noise all day. */
    for (int i = 0; i < 8; i++)  pio_gpio_init(pio, CPC_D0_PIN + i);
    for (int i = 0; i < 16; i++) { gpio_init(CPC_A0_PIN + i); gpio_set_dir(CPC_A0_PIN + i, GPIO_IN); }
    for (int p = CPC_IORQ_PIN; p <= CPC_WR_PIN; p++) {
        gpio_init(p); gpio_set_dir(p, GPIO_IN); gpio_pull_up(p);
    }
    /* DIR must be HIGH before anything else happens. High is A to B, which
     * is the CPC driving us; low is us driving the CPC. U1's CE is tied to
     * ground so the buffer is always enabled, and the RP2350 brings its pads
     * up with the pull-DOWN enabled -- so from reset until this line runs,
     * the card is wired to drive the Z80's data bus. Nothing is damaged,
     * because R27-R34 bound it to about 50 mA a line, but the machine will
     * not boot. Drive it high as a plain GPIO first, pull it up so the pad
     * favours the safe direction even while the PIO is being set up, and
     * only then hand the pin over. */
    gpio_init(CPC_DIR_PIN);
    gpio_put(CPC_DIR_PIN, 1);
    gpio_set_dir(CPC_DIR_PIN, GPIO_OUT);
    gpio_pull_up(CPC_DIR_PIN);
    pio_gpio_init(pio, CPC_DIR_PIN);
    pio_sm_set_consecutive_pindirs(pio, SM_WRITE, CPC_D0_PIN, 8, false);

    uint off_w = pio_add_program(pio, &cpc_io_write_program);
    uint off_r = pio_add_program(pio, &cpc_io_read_program);

    /* Write watcher: samples everything from D0 up, jmp_pin on /WR. */
    pio_sm_config cw = cpc_io_write_program_get_default_config(off_w);
    sm_config_set_in_pins(&cw, CPC_D0_PIN);
    sm_config_set_in_shift(&cw, true, false, 32);   /* shift right, no autopush */
    sm_config_set_jmp_pin(&cw, CPC_WR_PIN);
    pio_sm_init(pio, SM_WRITE, off_w, &cw);
    pio_sm_set_enabled(pio, SM_WRITE, true);

    /* One read responder per port address, jmp_pin on /IORQ. */
    for (uint i = 0; i < N_PORTS; i++) {
        uint sm = SM_READ0 + i;
        pio_sm_config cr = cpc_io_read_program_get_default_config(off_r);
        sm_config_set_in_pins(&cr, CPC_A0_PIN);
        sm_config_set_in_shift(&cr, true, false, 32);
        sm_config_set_out_pins(&cr, CPC_D0_PIN, 8);
        sm_config_set_set_pins(&cr, CPC_DIR_PIN, 1);
        sm_config_set_jmp_pin(&cr, CPC_IORQ_PIN);
        pio_sm_init(pio, sm, off_r, &cr);
        /* And the state machine's own idea of the pin, before it runs: a
         * freshly initialised SM would otherwise drive DIR low the moment it
         * took the pad, which is the direction we have just spent four lines
         * avoiding. */
        pio_sm_set_pins_with_mask(pio, sm, 1u << CPC_DIR_PIN, 1u << CPC_DIR_PIN);
        pio_sm_set_pindirs_with_mask(pio, sm, 1u << CPC_DIR_PIN, 1u << CPC_DIR_PIN);
        pio_sm_set_enabled(pio, sm, true);
        pio_sm_put_blocking(pio, sm, ports[i]);     /* the address it answers */
    }
}

void cpc_bus_poll(void)
{
    /* Writes the state machine caught. */
    while (!pio_sm_is_rx_fifo_empty(pio, SM_WRITE)) {
        uint32_t w = pio_sm_get(pio, SM_WRITE);
        uint8_t  data = w & 0xFF;
        uint16_t addr = (w >> 8) & 0xFFFF;
        bool     iorq = (w >> (CPC_IORQ_PIN - CPC_D0_PIN)) & 1;

        if (iorq) continue;                          /* memory write, not ours */

        if ((addr >> 8) == 0xFF) {          /* &FFxx: an Amdrum sample */
            ls4_proto_amdrum(data);
            write_count++;
            continue;
        }

        /* The upper-ROM select register. The CPC decodes it on A13 being low
           rather than on the whole address, which is why software writes to
           &DF00 but hardware must not insist on it. The number goes to every
           expansion at once and each answers only for its own. */
        if (!(addr & 0x2000u)) {
            ld_rom_select(data);
            write_count++;
            continue;
        }
        for (uint i = 0; i < N_PORTS; i++) {
            if (addr == ports[i]) { ls4_proto_write(data); write_count++; break; }
        }
    }

    /* Each read responder pushes a word when the CPC has taken a byte. That
     * is what advances a getter or a download -- the bus cycle itself,
     * rather than a timer on either side. */
    for (uint i = 0; i < N_PORTS; i++) {
        uint sm = SM_READ0 + i;
        while (!pio_sm_is_rx_fifo_empty(pio, sm)) {
            (void)pio_sm_get(pio, sm);
            ls4_proto_read_event();
        }
    }

    /* Refill. While a sequence is in flight only ONE byte may be queued: a
     * deeper queue would hand the CPC stale copies of a value that has
     * already been superseded. When nothing is in flight the byte is the
     * same every time, so the FIFO is filled and the refill cost disappears.
     */
    uint8_t status = ls4_proto_status();
    if (ls4_proto_read_pending()) {
        for (uint i = 0; i < N_PORTS; i++) {
            uint sm = SM_READ0 + i;
            if (pio_sm_is_tx_fifo_empty(pio, sm)) pio_sm_put(pio, sm, status);
        }
    } else {
        for (uint i = 0; i < N_PORTS; i++) {
            uint sm = SM_READ0 + i;
            while (!pio_sm_is_tx_fifo_full(pio, sm)) pio_sm_put(pio, sm, status);
        }
    }
}

uint32_t cpc_bus_writes(void) { return write_count; }

/* The firmware's audio sink for Amdrum, overriding the weak stub in
   ls4_proto.c. Called straight from the bus poll, so a sample reaches the PWM
   within a poll iteration -- against the ~66 us between CPC writes at typical
   Amdrum rates, that is well under a percent of a sample period. */
void ls4_audio_sample(uint8_t level)
{
    audio_mix_write(level);
}
