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
#include <stdio.h>
#include <string.h>
#include "cpc_bus.h"
#include "ls4_proto.h"
#include "rom_emu.h"
#include "hardware/pio.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "pico/time.h"
#include "cpc_bus.pio.h"
#include "hardware/timer.h"
#include "hardware/sync.h"
#include "audio_mix.h"
#include "playcity.h"
#include "opl_dev.h"
#include "fdc.h"
#include "ls4_rtc.h"
#include "hardware/dma.h"
#include "sp0256_speak.h"

/* The three addresses LambdaSpeak answers on: &FBEE and its &FAEE mirror for
 * the SSA-1, and &FBFE for the DK'tronics. One read state machine each. */
static const uint16_t ports[] = { LS4_ADDR_SSA1, LS4_ADDR_MIRROR, LS4_ADDR_DK };
#define N_PORTS (sizeof ports / sizeof ports[0])

/* The status byte currently sitting in each read FIFO, so a change can be
   noticed and the stale copies dropped. See the refill in cpc_bus_poll().
   One per port, because MIDI mode answers &FBEE and &FBFE differently --
   the byte and whether there is one. Every other mode fills all three
   alike, and the interrupts that prime the FIFOs always do. */
static volatile uint8_t  status_held[N_PORTS];
static volatile bool     status_primed;
/* Set by the read drain when the CPC has taken a MIDI IN byte, so the refill
   knows the queued copies are spent even if the next byte happens to equal
   the one just read. */
static volatile bool     midi_read_seen;
/* True while Amdrum owns the audio path, so the write ISR can set the duty
   without calling into ls4_proto to ask. Kept current by cpc_bus_poll(). */
static volatile bool     amdrum_live;

/*  A DMA channel that feeds &FBEE's read FIFO straight from a download.
 *
 *  The main loop cannot keep that FIFO fed against a fast reader and it is
 *  not close: the FIFO is four deep, the loop comes round about every nine
 *  microseconds, and a ROM reading in tight machine code empties four bytes
 *  in twelve. Measured on the vector head's &E9 reply, with the FIFO kept
 *  full in software, 13 of 42 reads still starved.
 *
 *  A stream is the one thing here a DMA serves better, because its bytes are
 *  contiguous and known in advance and the state machine raises a DREQ the
 *  moment it has room. So the loop hands the rest of the stream over and
 *  stops participating.
 *
 *  Only SM_READ0 (&FBEE) gets this. A download streams through one port and
 *  that is the one every driver uses; the mirror and the DK port keep being
 *  topped up by hand, which is ample for anything that polls them.
 *
 *  It is armed only while a download is in flight and disarmed the moment
 *  one ends, so the status path -- which is what Roland in Space and every
 *  speech driver read -- is never owned by a DMA. */
static int               dl_dma = -1;
static bool              dl_dma_live;
static uint32_t          dl_dma_gen;    /* the stream it was armed for */
/* Bumped whenever the write ISR primes the FIFOs, so the main loop can tell
   that it did and not undo it with a byte computed before the write. */
static volatile uint32_t ald_gen;
/* The busy byte, worked out by the main loop so the ISR does not have to call
   into ls4_proto for it. 0 means "no SP0256 mode, leave the FIFOs alone". */
static volatile uint8_t  ald_busy_byte;
/*  The fast clock getters (ls4_proto.c, ls4_proto_fast_getters): whether a
    write of &D2-&D9 to &FBEE is one right now, and how many the interrupt
    has answered against how many the main loop has been told about. */
static volatile uint8_t  getter_fast;
static volatile uint32_t fast_get_primed, fast_get_taken;

int ls4_bus_fast_getter_taken(void)
{
    if (fast_get_taken == fast_get_primed) return 0;
    fast_get_taken++;
    return 1;
}
/* ...and the byte for once the latch has been taken, served by the alarm. */
static volatile uint8_t  ald_taken_byte;
static int ald_alarm = -1;
/* How long the handler takes to get that byte into the FIFOs. The SSA-1
   handshake reads about 4 us after the write, so this is the number that
   decides whether a game hears anything, and it is worth watching rather
   than inferring from a trace that holds only the first few events. */
static volatile uint32_t pri_last, pri_min = 0xFFFFFFFFu, pri_max, pri_n, pri_late;
/* Reads answered out of an empty TX FIFO, which serve the address instead of
   the status byte. The PIO reports what it served, and anything above 0xFF
   could only have come from `pull noblock` falling back to X. */
static volatile uint32_t rd_starved;
static volatile uint32_t rd_healed;     /* streams finished by the rule above
                                          the refill: their last reports lost */
static volatile uint32_t rd_predated;   /* reads that beat the sequence they
                                           would otherwise have advanced */
/* Reads of a port the current mode does not answer on -- a foreign ROM
   polling its own hardware. Counted, not traced. */
static volatile uint32_t rd_foreign;



#define SM_WRITE 0
#define SM_READ0 1

/* The read responders live on pio0 and so does the ROM responder, because
 * both drive DIR and one GPIO has exactly one owner. That fills pio0: three
 * read state machines and one ROM one. The write watcher has no such tie, so
 * it moved to pio2 -- which RP2350 has and RP2040 does not. */
static PIO pio  = pio0;         /* the read responders */
static PIO wpio = pio2;         /* the write watcher   */

/*  A trace of the first speech-port events after boot, with microsecond
    timestamps and the status byte standing in the FIFOs at the time.

    The SSA-1 handshake is three reads inside 25 us, so a dump that only
    counts events cannot say which stage failed, and the LED cannot either.
    This records the sequence itself, which is the only way to tell "the game
    never asked" from "it asked and we answered wrongly". */
#define TRC_N 64
static struct { uint32_t us; char kind; uint16_t val; uint8_t port, tx; } trc[TRC_N];
static volatile uint32_t trc_n;

static inline __attribute__((always_inline)) void trc_put(char kind, uint16_t val, uint8_t port)
{
    const uint32_t n = trc_n;
    if (n >= TRC_N) return;
    trc[n].us = time_us_32(); trc[n].kind = kind;
    trc[n].val = val;         trc[n].port = port;
    /* How many bytes the responder had in hand at that instant. An underrun
       serves the sampled address instead of a status byte, so knowing the
       depth at every step is the difference between seeing the cause and
       guessing at it. */
    trc[n].tx  = (uint8_t)pio_sm_get_tx_fifo_level(pio, SM_READ0 + port);
    trc_n = n + 1;
}

void cpc_bus_trace_clear(void) { trc_n = 0; }
static uint32_t write_count;

/* D4 READ and D5 WRITE, both on GP45 -- docs/leds.md describes them and
 * nothing drove them until now. One pin for both, so this is "the card saw
 * a bus cycle" rather than a direction indicator, which is still the single
 * most useful thing to have blinking while bringing the bus up: it says the
 * PIO matched an address without anyone needing a scope or a console. */
#define CPC_ACT_PIN 45
#define ACT_MS      100

static uint32_t act_until;

/*  Whether those two get driven at all.
 *
 *  Blinking on every matched cycle is the right default while the bus is
 *  being brought up, and the wrong one everywhere else: a running CPC touches
 *  &FBEE constantly -- the firmware's own status reads included -- so D4 and
 *  D5 flicker continuously, which is a distraction on video and a nuisance on
 *  a desk at night. &C5 00 turns them off, &C5 01 brings them back.
 *
 *  Deliberately NOT restored by |RESET. This is a preference about the card's
 *  own indicators rather than protocol state, and a demo that resets the card
 *  between pieces should not have the flicker come back each time. A power
 *  cycle is what restores the default. */
static bool act_enabled = true;

/* Idle is the pin as an INPUT, not a low output. D4 and D5 sit anti-parallel
 * across GP45 -- +3V3 through R35 into D4's cathode on one side, D5's anode
 * out through R36 to ground on the other -- so low lights READ, high lights
 * WRITE, and only hi-Z is dark: two LEDs in series want about 3.9 V and the
 * rail is 3.3. See docs/leds.md.
 *
 * Driving it low as an output, which this did first, is "READ, permanently". */
static void act_off(void)
{
    gpio_set_dir(CPC_ACT_PIN, GPIO_IN);
    act_until = 0;
}

/*  When the CPC last touched one of our ports, whether or not the lights are
    on. Flash cannot be erased while the CPC might be running code out of a
    card-served ROM, and "the bus has gone quiet" is the only evidence this
    side has that it is not. */
static uint32_t bus_last_ms;

uint32_t cpc_bus_idle_ms(void)
{
    return to_ms_since_boot(get_absolute_time()) - bus_last_ms;
}

static void act_blip(bool write)
{
    bus_last_ms = to_ms_since_boot(get_absolute_time());
    if (!act_enabled) return;
    gpio_put(CPC_ACT_PIN, write);
    gpio_set_dir(CPC_ACT_PIN, GPIO_OUT);
    act_until = to_ms_since_boot(get_absolute_time()) + ACT_MS;
}

/*  The strong half of ls4_proto.c's weak hook; see there. Turning them off
    drives the pin back to hi-Z at once, because a blip that was in flight
    would otherwise leave whichever LED it had lit on until it timed out --
    or for good, if the timeout is what we just stopped running. */
void ls4_act_leds(int on)
{
    act_enabled = on != 0;
    if (!act_enabled) act_off();
}

/*  The emulated drive's light: D4 READ while a sector comes off the disc, D5
 *  WRITE while one goes on, held ACT_MS past the last call.
 *
 *  Deliberately NOT governed by &C5. That switch exists because &FBEE is
 *  polled constantly and the blips never stop; a drive light only moves when
 *  the disc does, and it is the thing you want to see.
 *
 *  And it counts as bus activity. cpc_bus_idle_ms() is what the main loop
 *  asks before it erases flash, and it used to hear only the speech ports --
 *  so a CPC halfway through a LOAD from our drive looked idle. */
void cpc_bus_disc_act(bool write)
{
    bus_last_ms = to_ms_since_boot(get_absolute_time());
    gpio_put(CPC_ACT_PIN, write);
    gpio_set_dir(CPC_ACT_PIN, GPIO_OUT);
    act_until = bus_last_ms + ACT_MS;
}

/*  The interrupts that may keep running while flash is being erased: the ones
 *  whose handlers, and everything they reach, are in SRAM -- checked from the
 *  binary, code and data both. The watcher and the latch alarm are this
 *  file's; flashdisc.c adds the ROM DMA counter. Anything else is in flash and
 *  must be masked, or it faults the moment it fires with XIP off. */
uint64_t cpc_bus_sram_irqs(void)
{
    uint64_t m = 1ull << PIO2_IRQ_0;
    if (ald_alarm >= 0) m |= 1ull << (TIMER0_IRQ_0 + (unsigned)ald_alarm);
    return m;
}

static volatile bool opl_seen;      /* the ISR took a write for the OPL3 */

void cpc_bus_act_tick(void)
{
    if (opl_seen) { opl_seen = false; cpc_bus_disc_act(true); }   /* D5, and the bus is busy */
    if (act_until && to_ms_since_boot(get_absolute_time()) >= act_until) act_off();
}

/* Everything the write watcher caught, matched or not, so the console can
 * answer "does the PIO see the bus at all?" without a logic analyser. */
#define SEEN_N 16
static uint32_t seen[SEEN_N];
static unsigned seen_at, seen_total, seen_full;

#define ROM_ROMEN_PIN 28                /* CPC pin 42, active low */
#define CPC_A15_PIN   23                /* upper ROM when high */

/* ---- the write path, and why the ROM select left it -------------------
 *
 * Everything the write watcher catches used to be sorted in cpc_bus_poll(),
 * from the main loop. That is fine for a port write, which nobody is waiting
 * on, and hopeless for the upper-ROM select: the CPC does OUT (&DF00),n and
 * reads &C000 microseconds later, while the loop -- measured at 4.43 us a
 * pass -- has not necessarily come round even once. The responder armed
 * after the header read was over, and the next select disarmed it again.
 *
 * So the FIFO is now drained in an interrupt. The select is acted on there
 * and nothing else is: every other cycle goes into a software queue for the
 * main loop to sort at its leisure. That also retires the other problem with
 * draining from the loop -- the PIO's RX FIFO is four deep and discards
 * silently when full, and it was overflowing. This queue is 256.
 *
 * I/O cycles arrive at a few hundred a second, so an interrupt per cycle
 * costs nothing measurable. */
#define WQ_N 256                        /* power of two */
static volatile uint32_t wq[WQ_N];
static volatile uint32_t wq_head, wq_tail, wq_drops;
/* Read reports the full queue lost, counted apart from writes: a getter's
   polling fills the queue with reads while the main loop sits in a 3 ms I2C
   clock read, and lumping those in made "lost writes" read 12,000 a minute
   when no write had been lost at all. */
static volatile uint32_t wq_drops_rd;
/* Whether the ISR primed the read FIFOs for that word, so the drain knows
   not to throw the primed bytes away. See the drain. */
static volatile uint8_t  wq_primed[WQ_N];

/*  Whether any write still queued behind the one being drained was primed by
    the interrupt. The queue is the interrupt's to fill and the loop's to
    empty, so reading it from the loop is safe: at worst a word arrives
    during the scan and is missed, and that word will be drained itself. */
static bool later_primed(void)
{
    for (uint32_t k = wq_tail; k != wq_head; k = (k + 1u) & (WQ_N - 1u))
        if (wq_primed[k]) return true;
    return false;
}
/* I/O cycles the main loop would have ignored, filtered in the ISR rather
   than queued. This is most of them: the watcher triggers on /IORQ. */
static volatile uint32_t wq_foreign;

/* How long the CPC leaves between selecting a ROM and reading it. This is
 * THE number for deciding whether an interrupt is fast enough or the compare
 * has to move into PIO, and until now it has been guessed at. Armed by the
 * select, stopped by the first upper-ROM read after it. */
static volatile uint32_t sel_us, gap_last, gap_min = 0xFFFFFFFFu, gap_max;
static volatile uint32_t gap_n, gap_awaiting, gap_missed;

/* Upper-ROM reads the CPC has attempted while one of our slots was the
 * selected one. Against the bytes the DMA chain actually served, this says
 * whether the responder is missing reads or returning wrong data -- which
 * are different faults and look identical from the CPC's side. */
static volatile uint32_t up_reads;
static volatile int      rom_live;

/* The protocol conversation, as it happens: every byte the CPC writes to
 * one of our ports and every read of one, in order. When a ROM's init talks
 * to the card and then stops, this is what says which command it stopped
 * on -- which no amount of staring at the bus can tell you. */
#define PLOG_N 64
static volatile uint16_t plog[PLOG_N];   /* 0x100|byte = write, 0x200 = read */
static volatile unsigned plog_i;

static inline void plog_put(uint16_t e)
{
    plog[plog_i % PLOG_N] = e;
    plog_i++;
}

/* Armed only by a select that matched one of our slots, and disarmed by the
 * first upper-ROM read or after GAP_BUDGET edges, whichever comes first.
 *
 * Both of those are load-bearing. /ROMEN falls on EVERY ROM read the machine
 * does, and the OS and BASIC both live in ROM, so that is a continuous
 * stream -- hundreds of thousands a second. The first version of this armed
 * on every select and disarmed only on an upper-ROM read that might never
 * come, so the handler ran away and starved everything, USB included: the
 * card simply stopped answering. Arming only on a match makes it rare, and
 * the budget makes it finite even then. */
#define GAP_BUDGET 2000

/*  **Disarmed at the first upper-ROM read -- never left armed.**
 *
 *  It used to stay armed for as long as the selected slot was ours, to count
 *  every upper-ROM read against the bytes the DMA chain served. That is one
 *  interrupt per opcode fetch while the CPC runs from one of our ROMs, and
 *  since FutureOS runs from four of them (2026-11-17) it ran at ~330,000 a
 *  second, from flash. On 2026-11-20 the hang recorder caught it starving the
 *  main loop outright: 9 of its last 16 samples in here, the main loop frozen
 *  on one instruction for 3 s, the drive's command never processed, FutureOS
 *  hung at its first DIR of E and the USB console with it -- exactly the
 *  runaway the paragraph above describes, come back by another door.
 *
 *  The select-to-read gap needs only the first read, so that is all it
 *  takes now, and the handler and its disarm are in SRAM: it still runs a
 *  few times per select, thousands a second under FutureOS. */
static inline void __not_in_flash_func(romen_irq_disarm)(void)
{
    hw_clear_bits(&get_core_irq_ctrl(get_core_num())->inte[ROM_ROMEN_PIN / 8],
                  GPIO_IRQ_EDGE_FALL << (4 * (ROM_ROMEN_PIN % 8)));
}

static void __isr __not_in_flash_func(romen_isr)(void)
{
    static uint32_t edges;
    gpio_acknowledge_irq(ROM_ROMEN_PIN, GPIO_IRQ_EDGE_FALL);
    if (!gap_awaiting) { edges = 0; romen_irq_disarm(); return; }

    /* A15 says upper or lower, and it is stable well before /ROMEN falls.
       Only an upper-ROM read is one we would have had to answer. */
    if (gpio_get(CPC_A15_PIN)) {
        up_reads++;
        const uint32_t g = time_us_32() - sel_us;
        gap_last = g;
        if (g < gap_min) gap_min = g;
        if (g > gap_max) gap_max = g;
        gap_n++;
    } else if (++edges < GAP_BUDGET) {
        return;                         /* the machine reading its own ROM */
    } else {
        gap_missed++;                   /* selected, and never read upper */
    }
    edges = 0;
    gap_awaiting = 0;
    romen_irq_disarm();
}

/*  Put one byte in front of every read state machine this mode owns.
 *
 *  In RAM and calling nothing: both callers are interrupts answering to a
 *  CPC that reads 4 us after it writes. Reads the main loop has not collected
 *  yet are drained first, because clearing takes the RX FIFO with it and
 *  those are the very reads the handshake is made of. */
/*  The whole critical section, and nothing else in it.
 *
 *  Three register writes: empty this one state machine's FIFO and put one
 *  byte in it. That is all the CPC's next read can consume, and the main loop
 *  tops the rest up within a pass.
 *
 *  The budget is brutal. The write watcher reports a write when /WR rises,
 *  and the I/O cycle of the IN A,(C) that follows an OUT (C),A begins about
 *  2 us later -- measured on the bench at 2 us flat, against a prime that
 *  also took 2 us. The state machine pulls its byte at the START of the read
 *  cycle, so losing by a hair means it serves the byte from before the write
 *  and the game reads "nothing reacted". That was the coin toss behind a
 *  first run being silent and a second speaking.
 *
 *  So everything that is not those three writes -- the other ports, the
 *  trace, the statistics -- happens afterwards, in prime_rest().  */
/*  Which read machines the disc controller has borrowed.
 *
 *  Indices into ports[], not state-machine numbers, because every loop that
 *  primes the speech status walks ports[] -- and those loops must skip a lent
 *  machine or they will overwrite the Main Status Register with an SSA-1
 *  status byte. That is the whole reason this is a mask and not a bool. */
#define LENT_MSR   1u                   /* ports[1], &FAEE -> FDC_MSR  (&FB7E or &FBF6) */
#define LENT_DATA  2u                   /* ports[2], &FBFE -> FDC_DATA (&FB7F or &FBF7) */
static volatile uint8_t lent;           /* bit k set: ports[k] is on loan */

/*  Whether the speech mode needs the two lendable ports: bit 0 &FAEE (the
 *  SSA-1 modes), bit 1 &FBFE (the DK'tronics modes). Power-up is SSA-1.
 *  See fdc_isr_port_seen(). */
static volatile uint8_t speech_needs = 1u;

int __not_in_flash_func(cpc_bus_speech_needs)(uint16_t addr)
{
    if (addr == LS4_ADDR_MIRROR) return (speech_needs & 1u) != 0;
    if (addr == LS4_ADDR_DK)     return (speech_needs & 2u) != 0;
    return 0;
}

/*  ---- the status register's feeder ---------------------------------------
 *
 *  A starved status read serves the port's low byte, &7E (&00 on the Vortex
 *  pair): RQM clear, so AMSDOS, Parados and VDOS simply poll again, and 4-6%
 *  of their polls did. FutureOS does not poll again -- ROM B dispatches
 *  `jp (hl)` on the status, and &7E lands mid-instruction: a half-read DIR
 *  (docs/futureos.md, gotcha 4; 1,195 of 25,994 starved, 2026-11-17).
 *
 *  So while the drive holds the loan, a DMA channel keeps the status
 *  responder's FIFO full from `msr_feed`, paced by the FIFO itself: every
 *  read the CPC makes is replaced within a few bus cycles, and a read can no
 *  longer find the FIFO empty. A CHANGE of status still clears the FIFO, as
 *  before, so no stale copy outlives it -- with the channel stopped across
 *  the clear, so it cannot slip one old word in behind it.
 *
 *  &10 until the first status is published: RQM clear and CB set, which is
 *  what every disc ROM reads as "wait", FutureOS included. */
static int               ch_msr = -1;
static volatile uint32_t msr_feed = 0x10u;
static volatile bool     msr_feed_on, msr_feed_started;
static uint8_t           msr_held = 0xFFu, msr_ever;

/*  Stopped with EN cleared FIRST, then aborted, then waited for -- with a
 *  bound on the wait.
 *
 *  The channel re-triggers itself (TRIGGER_SELF). A plain abort can end its
 *  sequence only for the self-trigger to start the next one, and
 *  dma_channel_abort() waits for BUSY to fall, which then never happens:
 *  spinning in the bus interrupt, that took the whole card down after a few
 *  FutureOS DIRs on 2026-11-17 -- no USB, the audio DMA repeating its last
 *  buffer. With EN clear the self-trigger is ignored, so the abort does end
 *  it; and the wait is bounded whatever the hardware does.
 *
 *  Pausing through EN alone, without the abort, was tried next and did not
 *  feed at all: every status read starved (111,156 of 111,157) and Parados
 *  waited at boot for an RQM that never came. So the start re-arms from
 *  scratch, as the version that fed did. */
static volatile uint32_t msr_feed_hangs;    /* bounded waits that ran out */

static void __not_in_flash_func(msr_feed_stop)(void)
{
    if (ch_msr < 0 || !msr_feed_on) return;
    hw_clear_bits(&dma_hw->ch[ch_msr].al1_ctrl, DMA_CH0_CTRL_TRIG_EN_BITS);
    dma_hw->abort = 1u << (uint)ch_msr;
    uint32_t n = 0;
    while ((dma_hw->abort & (1u << (uint)ch_msr)) ||
           (dma_hw->ch[ch_msr].ctrl_trig & DMA_CH0_CTRL_TRIG_BUSY_BITS)) {
        if (++n > 2000u) { msr_feed_hangs++; break; }
    }
    msr_feed_on = false;
}

static void __not_in_flash_func(msr_feed_start)(void)
{
    if (ch_msr < 0 || msr_feed_on) return;
    msr_feed_on = true;
    msr_feed_started = true;
    hw_set_bits(&dma_hw->ch[ch_msr].al1_ctrl, DMA_CH0_CTRL_TRIG_EN_BITS);
    dma_hw->ch[ch_msr].al1_transfer_count_trig =
        dma_encode_transfer_count_with_self_trigger(1);   /* re-arm and go */
}

/*  **The data register's stream: a sector or an answer, by DMA.**
 *
 *  The main loop used to stage the data register four bytes at a time, once
 *  a pass. A pass is ~33 us on the 6128 and FutureOS takes a sector byte
 *  every ~15 us (ROM B &FEF0: in, store, status, `jp (hl)` on it), so the
 *  four ran out whenever a pass ran long, and then two things had to happen
 *  within the ~8 us before its next status read, from the bus interrupt: RQM
 *  dropped, and the status feeder restarted on the new value. When either was
 *  late FutureOS read an empty FIFO -- &00 stored in the sector -- or an empty
 *  status, &00, which it dispatches to &FE00 -> &EF7F: the sector given up
 *  half way. Ten and 124 of those in three starts of LISP.64K from drive E,
 *  2026-11-19, and the third start's images were garbled.
 *
 *  So fdc.c hands over the whole run -- the rest of the sector, the rest of
 *  the answer -- and this channel keeps the FIFO full from it, paced by the
 *  FIFO, as the status feeder does: the FIFO cannot run dry in the middle,
 *  the status stays what it was for the whole run, and nothing is left for
 *  the interrupt to do in time except at the run's end.
 *
 *  Bytes, not words: an 8-bit write to TXF arrives replicated in all four
 *  lanes, the machine serves the low eight, and its report of what it
 *  served is the replicated word -- told apart from a starved read in
 *  fdc_drain_reads(). Copied to SRAM first, so the channel never reads
 *  PSRAM through the XIP cache behind the CPU's back. */
static int              ch_dat = -1;
static uint8_t          dat_buf[512];     /* one standard sector: the heap is tight */
static volatile bool    dat_live;
static volatile uint32_t dat_stop_hangs;

static void __not_in_flash_func(dat_stop)(void)
{
    if (ch_dat < 0 || !dat_live) return;
    /*  EN first, then the abort, then a bounded wait -- the order the status
        feeder learned (msr_feed_stop): a channel waiting on its DREQ is the
        case an abort alone is not trusted with. */
    hw_clear_bits(&dma_hw->ch[ch_dat].al1_ctrl, DMA_CH0_CTRL_TRIG_EN_BITS);
    dma_hw->abort = 1u << (uint)ch_dat;
    uint32_t n = 0;
    while ((dma_hw->abort & (1u << (uint)ch_dat)) ||
           (dma_hw->ch[ch_dat].ctrl_trig & DMA_CH0_CTRL_TRIG_BUSY_BITS)) {
        if (++n > 2000u) { dat_stop_hangs++; break; }
    }
    dat_live = false;
}

/*  Where cpc_io_read was loaded, kept because repoint() has to send a
 *  stopped machine back to the program's first instruction and the SDK has
 *  no accessor for a state machine's load offset. */
static uint read_prog_off;

static inline int is_lent(uint k) { return (lent >> k) & 1u; }

/*  Clear a read machine's FIFOs -- but NEVER a lent one.
 *
 *  A function rather than a guard at each call site, because guarding them by
 *  hand has now failed twice. The first time, six loops that top up the
 *  speech status were found and fixed and the data responder still came up
 *  full of status bytes. The second time, two bare clears that do not match
 *  the others' shape wiped two staged result bytes out of the FIFO before the
 *  CPC could read them -- `staged / in fifo : 2 / 0`, zero reads served, and
 *  Parados waiting for data that had been thrown away.
 *
 *  So the rule lives in one place and the call sites cannot get it wrong.
 *  repoint() and cpc_bus_fdc_msr() call pio_sm_clear_fifos() directly,
 *  because clearing a lent machine is exactly their job. */
/*  Enable or disable a read machine -- but NEVER a lent one.
 *
 *  The third thing the speech path did to a borrowed responder, after
 *  refilling its FIFO and clearing it: a mode change DISABLES the machine
 *  that serves &FBFE whenever no DK'tronics mode is selected, and that
 *  machine is the disc controller's data register while it is on loan. A
 *  disabled responder answers nothing, so the CPC read the data register
 *  16,882 times off a bus nobody was driving -- a screen of garbage and a
 *  crash -- while two staged bytes sat in a FIFO it could not reach, and we
 *  published "data ready" for 1,895,549 passes because they never left.
 *
 *  `read SM 3 (port fb7f ON LOAN to the FDC): tx=2 [disabled]` said all of
 *  that in one line, which is the only reason it took minutes instead of an
 *  evening. */
static inline void set_read_enabled(uint sm, bool on)
{
    if (sm >= SM_READ0 && sm < SM_READ0 + N_PORTS && is_lent(sm - SM_READ0))
        return;
    pio_sm_set_enabled(pio, sm, on);
}

static inline void clear_read_fifos(uint sm)
{
    if (sm >= SM_READ0 && sm < SM_READ0 + N_PORTS && is_lent(sm - SM_READ0))
        return;
    pio_sm_clear_fifos(pio, sm);
}

/*  When the interrupt last put an answer in front of a speech port -- a
 *  clock getter's value, an SSA-1 busy byte, the latch's taken byte. The main
 *  loop must not clear those FIFOs for a while after: see
 *  clear_speech_unless_primed(). */
static volatile uint32_t prime_at_us;
#define PRIME_GUARD_US 50u

static void __not_in_flash_func(prime_one)(uint sm, uint8_t byte)
{
    /* A write to the &FAEE mirror lands here with its state machine lent to
       the disc controller, and a status byte in that FIFO would be the next
       thing the CPC read from the FDC. */
    if (sm >= SM_READ0 && sm < SM_READ0 + N_PORTS && is_lent(sm - SM_READ0))
        return;
    clear_read_fifos(sm);
    pio_sm_put(pio, sm, byte);
    prime_at_us = time_us_32();
}

/*  **The main loop's clear of the speech FIFOs, never over a fresh answer.**
 *
 *  Both of its clears -- the one after draining a write, the one when the
 *  status changes -- used to check and then clear with interrupts on, and
 *  the second checked much earlier still (ald_gen, before the status was
 *  computed), and not for the clock getters at all. FutureOS sends &F3 and
 *  a clock getter 9 us apart; once the main loop stopped being starved
 *  (ae40a31) it drained the &F3 inside those 9 us often enough for the
 *  getter's answer to be primed between the check and the clear, and wiped:
 *  the clock on the screen glitched again, 2026-11-20.
 *
 *  So the check and the clear are one step with interrupts off, and an
 *  interrupt prime in the last 50 us -- the CPC's IN comes 4 us after its
 *  OUT, its status polls within 30 -- skips the clear. What the clear was
 *  for, dropping copies queued before the write, the prime has already done.
 *  The pass's top-up then puts the status behind whatever is there. */
/*  In SRAM: it holds interrupts off, and from flash a few cache misses --
 *  the disc image streams through the same cache -- would hold them off for
 *  microseconds, long enough to make the drive's status late for FutureOS
 *  (ec8f890 ran this every pass inside the guard, and a LISP.64K load lost
 *  two sectors). spc_off_max, in 'd', says how long it really takes. */
static volatile uint32_t spc_off_max, spc_runs, spc_skips;
static bool __not_in_flash_func(clear_speech_unless_primed)(void)
{
    const uint32_t irq = save_and_disable_interrupts();
    const uint32_t t0 = timer_hw->timerawl;
    const bool fresh = (t0 - prime_at_us) < PRIME_GUARD_US;
    if (!fresh)
        for (uint k = 0; k < N_PORTS; k++) clear_read_fifos(SM_READ0 + k);
    const uint32_t dt = timer_hw->timerawl - t0;
    restore_interrupts(irq);
    if (dt > spc_off_max) spc_off_max = dt;
    spc_runs++;
    if (fresh) spc_skips++;
    return !fresh;
}

/* The rest of the work, off the critical path: the mirror port, the stale
   bytes, and the reads the main loop had not collected. */
static void __not_in_flash_func(prime_rest)(uint skip_sm, uint8_t byte)
{
    for (uint k = 0; k < N_PORTS; k++) {
        const uint sm = SM_READ0 + k;
        if (!(pio->ctrl & (1u << sm))) continue;
        if (is_lent(k)) continue;       /* the disc controller owns this one */
        if (sm != skip_sm) {
            while (!pio_sm_is_rx_fifo_empty(pio, sm))
                trc_put('R', (uint16_t)pio_sm_get(pio, sm), (uint8_t)k);
            clear_read_fifos(sm);
        }
        while (!pio_sm_is_tx_fifo_full(pio, sm)) pio_sm_put(pio, sm, byte);
    }
    for (uint k = 0; k < N_PORTS; k++)
        if (!is_lent(k)) status_held[k] = byte;
    status_primed = true;
    ald_gen++;
    prime_at_us = time_us_32();
}

static void __not_in_flash_func(prime_reads)(uint8_t byte)
{
    for (uint k = 0; k < N_PORTS; k++) {
        if (!(pio->ctrl & (1u << (SM_READ0 + k)))) continue;
        if (is_lent(k)) continue;
        const uint sm = SM_READ0 + k;
        while (!pio_sm_is_rx_fifo_empty(pio, sm)) {
            trc_put('R', (uint16_t)pio_sm_get(pio, sm), (uint8_t)k);
        }
        clear_read_fifos(sm);
        while (!pio_sm_is_tx_fifo_full(pio, sm)) pio_sm_put(pio, sm, byte);
    }
    for (uint k = 0; k < N_PORTS; k++)
        if (!is_lent(k)) status_held[k] = byte;
    status_primed = true;
    ald_gen++;
    prime_at_us = time_us_32();
}

/*  The latch has been held long enough; report it taken.
 *
 *  This is the third of Roland in Space's three reads, and it used to be left
 *  to the main loop's change detection. That worked when the loop happened to
 *  come round in time and not when it did not -- the game was silent on a
 *  first run and spoke on a second or third, with the only difference being
 *  how warm things were. A hardware alarm is not a race. */
static void __isr __not_in_flash_func(ald_alarm_isr)(void)
{
    timer_hw->intr = 1u << ald_alarm;          /* acknowledge */
    const uint8_t taken = ald_taken_byte;
    if (taken) { prime_reads(taken); trc_put('L', taken, 0); }
}

/*  In RAM, not flash, and this is not an optimisation.
 *
 *  Measured on hardware: 18 us between seeing a speech-port write and getting
 *  the busy byte into the read FIFOs. The SSA-1 handshake gives us 4. The path
 *  is two cold cross-unit calls and some PIO register work -- nothing, in
 *  cycles -- but it runs from flash through an XIP cache that core 1 is
 *  thrashing with DECtalk, and after a couple of hundred seconds of gameplay
 *  none of it is resident. IRQ priority was not the problem; PIO2_IRQ_0 is
 *  already at 0x40, above the GPIO bank's 0x80.
 *
 *  It also explains why the ROM path has always been marginal: the CPC asks
 *  for the byte 17 us after the select, against an ISR that took 18.  */
/*  How long a ROM select takes to APPLY, and how long after the interrupt
 *  started.
 *
 *  This ISR lives in SRAM but the functions it calls first did not: the
 *  select path is ld_rom_select -> ld_rom_image, ld_rom_point_at -> two SDK
 *  pin helpers, every one of them in flash. That was survivable while the
 *  only other XIP user was DECtalk. It may not be now, because the disc image
 *  is in PSRAM behind the SAME cache, and one sector read streams 512 bytes
 *  through it. Until the select is applied the card is still answering for
 *  the previous ROM -- and a CPC that has just switched to BASIC is a few
 *  microseconds from its next upper-ROM fetch.
 *
 *  Measured rather than argued, because that is a hypothesis: the histogram
 *  is microseconds, buckets <1, 1, 2-3, 4-7, 8-15, 16+.  */
static volatile uint32_t sel_apply_hist[6], sel_apply_max, sel_entry_max;
static volatile uint32_t fdc_hook_max;
/*  How long one invocation of the handler runs, and how many words it drains.
 *  A select is applied only when the loop reaches it, so a long invocation
 *  delays it however fast the select itself is. */
static volatile uint32_t isr_us_max, isr_words_max;

/*  gpio_set_irq_enabled(ROM_ROMEN_PIN, GPIO_IRQ_EDGE_FALL, true), as the SDK
 *  does it (hardware_gpio/gpio.c, BSD-3) but from SRAM: the SDK's copy is in
 *  flash, and this is called from the handler right after a select of ours,
 *  ahead of whatever else is queued. */
static inline void __not_in_flash_func(romen_irq_arm)(void)
{
    gpio_acknowledge_irq(ROM_ROMEN_PIN, GPIO_IRQ_EDGE_FALL);   /* stale edges */
    hw_set_bits(&get_core_irq_ctrl(get_core_num())->inte[ROM_ROMEN_PIN / 8],
                GPIO_IRQ_EDGE_FALL << (4 * (ROM_ROMEN_PIN % 8)));
}

static inline void sel_apply_note(uint32_t dt, uint32_t from_entry)
{
    const unsigned b = dt < 1u ? 0 : dt < 2u ? 1 : dt < 4u ? 2
                     : dt < 8u ? 3 : dt < 16u ? 4 : 5;
    sel_apply_hist[b]++;
    if (dt > sel_apply_max)         sel_apply_max = dt;
    if (from_entry > sel_entry_max) sel_entry_max = from_entry;
}

static void __isr __not_in_flash_func(cpc_write_isr)(void)
{
    const uint32_t t_isr = time_us_32();
    cpc_bus_isr_runs++;
    uint32_t words = 0;
    while (!pio_sm_is_rx_fifo_empty(wpio, SM_WRITE)) {
        const uint32_t w    = pio_sm_get(wpio, SM_WRITE);
        bool primed = false;
        words++;
        const uint16_t addr = (uint16_t)((w >> 8) & 0xFFFFu);
        const bool iorq = (w >> (CPC_IORQ_PIN - CPC_D0_PIN)) & 1u;
        const bool wr   = (w >> (CPC_WR_PIN   - CPC_D0_PIN)) & 1u;

        /*  The execution trace's events (rom_hw.c). Writes: ROM select,
         *  gate-array RMR, the controller and the peripheral reset. Without
         *  /WR: a PPI read is the firmware's keyboard or vsync poll; the FDC's
         *  own ports are too frequent to keep; anything else is almost
         *  certainly an interrupt acknowledge, whose address is the PC. */
        if (!iorq) {
            const uint8_t  d  = (uint8_t)(w & 0xFFu);
            const uint8_t  hi = (uint8_t)(addr >> 8);
            if (!wr) {
                if (!(addr & 0x2000u))                           rom_trace_event('S', addr, d);
                else if ((addr & 0xC000u) == 0x4000u && (d & 0xC0u) == 0x80u)
                                                                  rom_trace_event('G', addr, d);
                else if (addr == FDC_DATA)                        rom_trace_event('W', addr, d);
                else if (addr == 0xFA7Eu)                         rom_trace_event('M', addr, d);
                else if (addr == 0xF8FFu)                         rom_trace_event('R', addr, d);
            } else if (hi >= 0xF4u && hi <= 0xF7u) {
                rom_trace_event('K', addr, d);
            } else if (addr != FDC_MSR && addr != FDC_DATA) {
                rom_trace_event('I', addr, d);
            }
        }

        /*  GO's loan follows the CPC: the drive's ports claim the two
         *  responders, the speech path's &FBFE/&FAEE take them back. An exact
         *  16-bit match, so an interrupt acknowledge would need its PC to be
         *  one of these five addresses to be mistaken for one. */
        if (!iorq && (addr == FDC_MSR || addr == FDC_DATA || addr == FDC_MOTOR
                      || addr == LS4_ADDR_DK || addr == LS4_ADDR_MIRROR))
            fdc_isr_port_seen((uint16_t)addr);

        /* The one thing that cannot wait. A13 low is the CPC's own decode
           for the upper-ROM select; it broadcasts the number to every
           expansion and each answers only for its own. */
        if (!iorq && !wr && !(addr & 0x2000u)) {
            const uint32_t t_sel = time_us_32();
            ld_rom_select((uint8_t)(w & 0xFFu));
            sel_apply_note(time_us_32() - t_sel, time_us_32() - t_isr);
            /* Time it only when the select was ours. Arming on every select
               means arming on every ROM the CPC probes, which is most of
               them, and the handler below is far too hot to leave running
               on a machine that is simply executing from ROM. */
            rom_live = (ld_rom_active_slot() >= 0);
            if (rom_live && !gap_awaiting) {
                sel_us = time_us_32();
                gap_awaiting = 1;
                romen_irq_arm();
            }
            continue;
        }

        /*  The OPL3, stamped with the time and queued for core 1. &FFC4-&FFC7
         *  are inside Amdrum's page, so in Amdrum mode they are Amdrum's. The
         *  peripheral reset silences it as well -- in step with the writes,
         *  which is why that is here and not in the main loop with the rest. */
        if (!iorq && !wr && !amdrum_live && opl_is_port(addr)) {
            opl_bus_write(addr, (uint8_t)(w & 0xFFu), timer_hw->timerawl);
            opl_seen = true;
            continue;
        }
        if (!iorq && !wr && addr == 0xF8FFu) opl_bus_reset(timer_hw->timerawl);

        /*  Amdrum, and it cannot wait either.
         *
         *  One write is one PCM sample and the duty must change at that
         *  instant, because the duty IS the output -- there is no buffer for
         *  it to be late into. This used to be applied from the main loop,
         *  which drains the queue the ISR fills, so the CPC's evenly spaced
         *  writes reached the DAC in clumps whenever the loop came round:
         *  the waveform with its timing taken away.
         *
         *  Mike heard it plainly. Clean after a reset, much worse on a second
         *  run -- because the second run left an allophone sustaining from
         *  the mode-change preamble, the speech core then ran continuously,
         *  the main loop slowed, and the jitter grew with it. Nothing about
         *  that reaches the duty any more.
         *
         *  Stored straight through the published pointer rather than through
         *  pwm_set_chan_level(), for the usual reason: a cross-unit call from
         *  here goes to a veneer in flash. */
        if (!iorq && !wr && (addr >> 8) == 0xFFu) {
            if (amdrum_live && audio_mix_cc16) *audio_mix_cc16 = (uint16_t)(w & 0xFFu);
            /* and fall through, so the queue still feeds the counter and the
               level meter at their own, human, rate */
        }

        /* The other thing that cannot wait. A write of an allophone changes
           the status byte, and Roland in Space reads it 4 us later -- inside
           a single pass of the main loop, which is where the allophone is
           actually queued and where the FIFOs are normally refilled. By then
           the CPC has long since been handed the idle byte that was sitting
           in the FIFO before the write, read "nothing reacted", and given up.

           So the edge is produced here instead: tell the speech core its ALD
           latch is full, and put the busy byte where the next read will find
           it. The main loop still owns the steady state, and takes over
           when the latch window expires about 12 us from now. */
        /* Every I/O cycle aimed at one of our ports, whatever its
           direction, so the trace can show a write that arrived with control
           bits we did not expect instead of silently not showing it:
             W = write (what we act on)   r = read   i = /IORQ high  */
        for (uint i = 0; i < N_PORTS; i++) {
            if (addr != ports[i]) continue;
            /* Only ports this mode answers on. A background ROM polls the
               port it owns on every frame flyback -- DKSPEECH.ROM reads
               &FBFE 50 times a second whether or not we are in a DK mode --
               and logging those filled all 64 slots in 1.3 seconds, so the
               detection events this trace exists for were pushed out before
               anyone could read them. In SSA-1 mode they are not even ours
               to answer: SM 3 is disabled. */
            if ((iorq || wr)) {
                if (pio->ctrl & (1u << (SM_READ0 + i)))
                    trc_put(iorq ? 'i' : 'r', (uint8_t)(w & 0xFFu), (uint8_t)i);
                else
                    rd_foreign++;
            }
            break;
        }

        if (!iorq && !wr) {
            for (uint i = 0; i < N_PORTS; i++) {
                if (addr != ports[i]) continue;
                /*  A fast clock getter: the value, before the CPC's next IN.
                 *  See ls4_proto.c, "LambdaSpeak 3's fast getters". &FF is
                 *  "no clock", which is what FutureOS tests for. */
                const uint8_t d = (uint8_t)(w & 0xFFu);
                if (i == 0 && getter_fast && d >= 0xD2u && d <= 0xD9u) {
                    const uint8_t v = ls4_rtc_fast_ok ? ls4_rtc_fast[d - 0xD2u] : 0xFFu;
                    prime_one(SM_READ0, v);
                    /* and the status behind it, so FutureOS's wait for
                       ready (&DF80) finds it instead of a starved &EE */
                    for (uint k = 0; k < 3u; k++)
                        pio_sm_put(pio, SM_READ0, status_held[0]);
                    fast_get_primed++;
                    primed = true;
                    trc_put('W', d, 0);
                    trc_put('G', v, 0);
                    break;
                }
                const uint8_t  busy = ald_busy_byte;
                const uint32_t t0   = time_us_32();
                if (busy) {
                    /* Order matters. The latch flag first, because it is what
                       makes every later recomputation of the status agree
                       with what goes into the FIFOs. Then the one state
                       machine the CPC is about to read, and nothing else
                       until that is done. */
                    sp0256_speak_note_ald_at(t0);
                    prime_one(SM_READ0 + i, busy);
                    primed = true;
                    /* Armed by writing the register, not through the SDK: that
                       call lives in flash, which is exactly what this handler
                       cannot afford. */
                    if (ald_alarm >= 0)
                        timer_hw->alarm[ald_alarm] =
                            timer_hw->timerawl + SP0256_ALD_LATCH_US;
                    const uint32_t d = time_us_32() - t0;   /* measure HERE */
                    prime_rest(SM_READ0 + i, busy);
                    /* Tracing is instrumentation, so it waits its turn. */
                    trc_put('W', (uint8_t)(w & 0xFFu), (uint8_t)i);
                    trc_put('P', busy, (uint8_t)i);
                    pri_last = d;
                    if (d < pri_min) pri_min = d;
                    if (d > pri_max) pri_max = d;
                    if (d >= 4u)     pri_late++;
                    pri_n++;
                } else {
                    trc_put('W', (uint8_t)(w & 0xFFu), (uint8_t)i);
                }
                break;
            }
        }

        /*  A read of the disc controller's data register, answered IN THE
         *  INTERRUPT rather than left for the drain.
         *
         *  Parados takes a byte and then tests CB about 4 us later to decide
         *  whether another is coming. Four microseconds is well inside one
         *  main-loop pass, so a status refreshed only by fdc_tick() is one
         *  byte out of date at exactly the moment that decides the transfer:
         *  after the last byte it still says "more coming", and the CPC waits
         *  for a byte that will never arrive.
         *
         *  sp0256/host/fdcsim measured it across 32 timings. Refreshed by the
         *  loop alone, the sequence completes only where a pass happens to
         *  fall between two CPC accesses -- 11 of 32. Refreshed here as well,
         *  all 32 pass, including a 300 us pass against this card's measured
         *  358 us worst case.
         *
         *  This is the same trick, for the same reason, as prime_one() above:
         *  the CPC's next access comes sooner than the loop does. It does the
         *  minimum -- release the byte, republish the status -- and leaves
         *  staging the next one to the loop, because staging means calling
         *  into flash.  */
        if (lent && (uint16_t)addr == FDC_DATA
                 && ((w >> (CPC_WR_PIN - CPC_D0_PIN)) & 1u)) {
            const uint32_t t_hook = time_us_32();
            fdc_isr_after_data_read();
            const uint32_t dt = time_us_32() - t_hook;
            if (dt > fdc_hook_max) fdc_hook_max = dt;
        }

        /*  Only what the main loop acts on earns a queue slot.
         *
         *  The watcher triggers on /IORQ, so almost everything arriving here
         *  is the CPC talking to its own gate array, CRTC and PPI -- about
         *  15,000 cycles a second by the counters' own arithmetic, which
         *  fills 256 slots in 17 ms. The drain lives in cpc_bus_poll(),
         *  which is in flash, and in the emulation modes every utterance
         *  runs DECtalk on core 1, thrashing the XIP cache that drain has to
         *  fetch through. So the drain stalls, the queue fills with traffic
         *  that was never ours, and what goes over the side includes the
         *  writes that were.
         *
         *  Measured 2026-10-21: 1785 drops in &ED against 0 in &E2, with
         *  `matched writes` reading 3 while Roland in Space was writing
         *  allophones steadily. A dropped entry is never matched, so the
         *  game looked silent and looked as though it had never written.
         *
         *  The drain acts on exactly two things -- an Amdrum sample at
         *  &FFxx, and a cycle aimed at one of our three ports. ROM selects
         *  are handled above and never reach here. Everything else falls
         *  through the drain doing nothing, so dropping it here costs
         *  nothing and leaves the queue for what matters. */
        /*  PlayCity's six ports have to be admitted here too. They are not
         *  in `ports[]` because nothing reads them -- every PlayCity
         *  register is write-only -- so there is no read state machine to
         *  list them, and the filter below would drop every one. */
        /*  And the disc controller's two write ports, for the same
         *  reason: &FB7F and &FA7E are not in `ports[]` either, because the
         *  read half of the controller is not on the bus yet. This filter is
         *  the second place a new device must be listed, and the first one
         *  anybody forgets. */
        bool wanted = ((addr >> 8) == 0xFFu)         /* &FFxx: Amdrum */
                   || playcity_is_port((uint16_t)addr)
                   || fdc_is_write_port((uint16_t)addr);
        for (uint i = 0; i < N_PORTS && !wanted; i++)
            if (addr == ports[i]) wanted = true;
        if (!wanted) { wq_foreign++; continue; }

        const uint32_t next = (wq_head + 1u) & (WQ_N - 1u);
        if (next == wq_tail) {                          /* queue full */
            if (wr) wq_drops_rd++; else wq_drops++;     /* /WR high: a read */
            continue;
        }
        wq[wq_head] = w;
        wq_primed[wq_head] = primed;
        wq_head = next;

        /*  A write to the controller's data register: it is busy from this
         *  instant until the main loop hands it the byte. Called only once
         *  the word is QUEUED, so the count it keeps can never get ahead of
         *  the writes the controller will actually be given. See fdc.c. */
        if (!wr && addr == FDC_DATA) fdc_isr_after_data_write();
    }
    {
        const uint32_t dt = time_us_32() - t_isr;
        if (dt > isr_us_max)       isr_us_max = dt;
        if (words > isr_words_max) isr_words_max = words;
    }
}

/* Is U4 driving this pin, or are we reading our own pull-up?
 *
 * A 74LVC245 output sources and sinks milliamps; an internal pull is about
 * 50k. So flip the pull and watch: a level that follows it has nothing
 * driving it, and a level that ignores it is being held by the buffer. That
 * separates "U4's outputs never reach the Pico" from "U4 is driving, but its
 * inputs are not seeing the CPC" -- two faults at opposite ends of the same
 * chip, which no amount of staring at a dead signal can tell apart. */
static void pull_probe(const char *name, uint pin)
{
    const bool had_in = (gpio_get_dir(pin) == GPIO_IN);
    gpio_pull_down(pin); busy_wait_us(500); const bool lo = gpio_get(pin);
    gpio_pull_up(pin);   busy_wait_us(500); const bool hi = gpio_get(pin);
    printf("  %-7s GP%-2u  pull-down reads %d, pull-up reads %d  ->  %s\n",
           name, pin, lo, hi,
           (lo == hi) ? (lo ? "DRIVEN HIGH by U4" : "DRIVEN LOW by U4")
                      : "FLOATING -- nothing is driving it");
    gpio_pull_up(pin);
    (void)had_in;
}

void cpc_bus_debug(void)
{
    printf("\n-- cpc bus --\n");
    printf("control now : /IORQ=%d /RD=%d /WR=%d   (1 = idle high)\n",
           gpio_get(CPC_IORQ_PIN), gpio_get(CPC_RD_PIN), gpio_get(CPC_WR_PIN));
    printf("address now : %04x   data now: %02x   DIR=%d\n",
           (unsigned)((gpio_get_all64() >> CPC_A0_PIN) & 0xFFFFu),
           (unsigned)((gpio_get_all64() >> CPC_D0_PIN) & 0xFFu),
           gpio_get(CPC_DIR_PIN));
    printf("I/O cycles seen by the PIO   : %u\n", seen_total);
    printf("polls that found a FULL fifo : %u  (cycles were dropped)\n", seen_full);
    printf("writes lost, queue full      : %u  (OURS -- the card never saw them)\n",
           (unsigned)wq_drops);
    /*  A read report only feeds the disc controller, and only while a real
        one answers the CPC; with GO on the card answers itself and the
        report is merely counted. */
    printf("read reports lost, queue full: %u  (harmless unless GO is off)\n",
           (unsigned)wq_drops_rd);
    printf("foreign I/O filtered in the ISR: %u  (never queued)\n",
           (unsigned)wq_foreign);
    /*  The number that matters whenever a read came back wrong, and it was
        counted but never printed -- so every starvation diagnosis so far has
        been an inference from symptoms. A starved read is one the CPC made
        when our TX FIFO was empty: `pull noblock` served the sampled address
        instead, so it was handed &EE rather than a byte of ours. */
    printf("ROM select, us to apply  <1:%u 1:%u 2-3:%u 4-7:%u 8-15:%u 16+:%u"
           "   max %u (%u from ISR entry)\n",
           (unsigned)sel_apply_hist[0], (unsigned)sel_apply_hist[1],
           (unsigned)sel_apply_hist[2], (unsigned)sel_apply_hist[3],
           (unsigned)sel_apply_hist[4], (unsigned)sel_apply_hist[5],
           (unsigned)sel_apply_max, (unsigned)sel_entry_max);
    printf("FDC hook in the ISR, max : %u us\n", (unsigned)fdc_hook_max);
    printf("speech clear, irqs off   : max %u us, %u runs, %u skipped over a fresh answer\n",
           (unsigned)spc_off_max, (unsigned)spc_runs, (unsigned)spc_skips);
    printf("ISR invocation, max      : %u us, %u words   re-selects (no-op): %u\n",
           (unsigned)isr_us_max, (unsigned)isr_words_max, ld_rom_reselects());
    printf("reads that starved (served &EE) : %u%s\n", (unsigned)rd_starved,
           rd_starved ? "   <-- the CPC read faster than we refilled" : "");
    if (gap_n)
        printf("select -> upper-ROM read     : last %u us, min %u, max %u"
               "   (%u measured)\n",
               (unsigned)gap_last, (unsigned)gap_min, (unsigned)gap_max,
               (unsigned)gap_n);
    else
        puts("select -> upper-ROM read     : nothing measured yet");
    printf("upper-ROM reads timed        : %u   (the first after each select of ours)\n",
           (unsigned)up_reads);
    if (gap_missed)
        printf("selected but never read upper: %u\n", (unsigned)gap_missed);
    printf("matched writes to our ports  : %u\n", (unsigned)write_count);
    /* The byte this instant, and the byte the CPC would actually be handed.
       They differed for the whole of the SSA-1 detection hunt: the FIFOs held
       copies of the busy byte left over from the boot greeting. Printing both
       is how that is seen rather than inferred. */
    printf("uptime: %u ms   latch alarm: %d   mode: %u%s\n",
           (unsigned)(time_us_32() / 1000u), ald_alarm,
           (unsigned)ls4_proto_mode(),
           sp0256_ald_outstanding() ? "   ALD WRITE STILL OUTSTANDING" : "");
    if (pri_n)
        printf("write -> busy byte in FIFO  : last %u us, min %u, max %u"
               "   (%u primed, %u took 4 us or more -- the SSA-1 budget)\n",
               (unsigned)pri_last, (unsigned)pri_min, (unsigned)pri_max,
               (unsigned)pri_n, (unsigned)pri_late);
    {
        const uint8_t now = ls4_proto_status();
        printf("status now: %02x (AND C0 = %02x, SSA-1 wants 80)   "
               "queued in FIFOs: %02x%s\n",
               now, now & 0xC0u, status_held[0],
               status_primed ? "" : " (not primed)");
        /*  What the write ISR will prime with, and why it might not. A
         *  stream or getter still pending makes ls4_proto_status_ald()
         *  answer 0, and then nothing is primed at all -- the read straight
         *  after an allophone write sees the idle byte, which is how Roland
         *  in Space decides there is no SSA-1. */
        printf("write ISR primes: busy %02x taken %02x   reply pending: %s"
               " (%u bytes of a stream left)\n",
               ald_busy_byte, ald_taken_byte,
               ls4_proto_read_pending() ? "YES" : "no",
               (unsigned)ls4_proto_dl_left());
    }
    if (ch_msr >= 0)
        printf("drive status feeder: ch %d  ctrl %08x  count %08x  feed %02x  %s%s"
               "  tx=%u  waits that ran out: %u\n",
               ch_msr, (unsigned)dma_hw->ch[ch_msr].ctrl_trig,
               (unsigned)dma_hw->ch[ch_msr].transfer_count, (unsigned)(msr_feed & 0xFFu),
               msr_feed_on ? "on" : "off", msr_feed_started ? "" : " (never started)",
               pio_sm_get_tx_fifo_level(pio, SM_READ0 + LENT_MSR),
               (unsigned)msr_feed_hangs);
    if (ch_dat >= 0)
        printf("drive data stream  : ch %d  %s  left %u  stops that ran out: %u\n",
               ch_dat, dat_live ? "live" : "idle",
               (unsigned)dma_hw->ch[ch_dat].transfer_count, (unsigned)dat_stop_hangs);
    for (uint i = 0; i < N_PORTS; i++) {
        uint sm = SM_READ0 + i;
        /*  ports[i] is where this machine STARTED. A lent one answers the
         *  disc controller now, and a dump that says otherwise is the kind
         *  of diagnostic that costs an hour. */
        printf("read SM %u (port %04x%s): pc=%u  rx=%u  tx=%u%s\n", sm,
               is_lent(i) ? (i == LENT_MSR ? FDC_MSR : FDC_DATA) : ports[i],
               is_lent(i) ? " ON LOAN to the FDC" : "",
               pio_sm_get_pc(pio, sm) ,
               pio_sm_get_rx_fifo_level(pio, sm),
               pio_sm_get_tx_fifo_level(pio, sm),
               (pio->ctrl & (1u << (SM_READ0 + i))) ? "" : "  [disabled]");
    }
    puts("is U4 driving its outputs?");
    pull_probe("/IORQ",  CPC_IORQ_PIN);
    pull_probe("/RD",    CPC_RD_PIN);
    pull_probe("/WR",    CPC_WR_PIN);
    pull_probe("/ROMEN", 28);
    pull_probe("/RSET",  46);
    /* ROMDIS is the one that can stop a CPC reaching any external ROM at
       all. U5 buffers GP29 straight to J1 pin 43 -- one gate of the '32
       with its other input grounded -- so the pin IS the signal, and it is
       active HIGH. Low here means the card is keeping out of the way. */
    printf("ROMDIS  GP29  reads %d  -> external ROMs are %s\n",
           gpio_get(29), gpio_get(29) ? "DISABLED BY US" : "free (good)");
    printf("/ROMEN  GP28  reads %d\n", gpio_get(28));

    {
        const unsigned n = plog_i < PLOG_N ? plog_i : PLOG_N;
        {
        const uint32_t n = trc_n < TRC_N ? trc_n : TRC_N;
        if (rd_foreign)
        printf("reads of ports this mode ignores: %u  (a foreign ROM polling "
               "its own port)\n", (unsigned)rd_foreign);
    if (rd_healed)
        printf("streams finished with reports lost: %u  (a slow pass dropped read reports)\n",
               (unsigned)rd_healed);
    if (rd_predated)
        printf("reads that beat their sequence : %u  (discarded, not advanced)\n",
               (unsigned)rd_predated);
    if (rd_starved)
        printf("reads answered from an EMPTY fifo: %u  (served the address, "
               "not the status)\n", (unsigned)rd_starved);
    printf("speech-port trace (%u event%s, W=write P=ISR primed "
               "R=read):\n", (unsigned)n, n == 1 ? "" : "s");
        if (!n) puts("  nothing -- the CPC has not touched a speech port");
        for (uint32_t k = 0; k < n; k++) {
            const uint32_t d = k ? trc[k].us - trc[k - 1].us : 0;
            printf("  %8u ms  +%-7u us  %c  %04x  %04x  tx=%u",
                   (unsigned)(trc[k].us / 1000u), (unsigned)d,
                   trc[k].kind, ports[trc[k].port], trc[k].val, trc[k].tx);
            if (trc[k].kind == 'R')
                printf("  AND C0 = %02x%s", trc[k].val & 0xC0u,
                       trc[k].val > 0xFFu ? "   <- EMPTY FIFO, served the "
                                            "address" : "");
            puts("");
        }
    }
    printf("protocol, oldest first (W=write, r=read of our port):\n  ");
        unsigned runs = 0, last_port = 0;
        for (unsigned k = 0; k < n; k++) {
            const uint16_t e = plog[(plog_i - n + k) % PLOG_N];
            if (e & 0x200u) {
                const unsigned which = e & 3u;
                if (runs && which != last_port) {
                    printf("%04x*%u ", ports[last_port], runs); runs = 0;
                }
                last_port = which; runs++; continue;
            }
            if (runs) { printf("%04x*%u ", ports[last_port], runs); runs = 0; }
            printf("W%02x ", e & 0xFFu);
        }
        if (runs) printf("%04x*%u", ports[last_port], runs);
        puts(n ? "" : "nothing yet");
    }

    printf("last %d write-watcher words, newest last:\n", SEEN_N);
    for (unsigned i = 0; i < SEEN_N; ++i) {
        const uint32_t w = seen[(seen_at + i) % SEEN_N];
        if (!w) continue;
        printf("   %08lx  addr=%04x data=%02x /IORQ=%u /RD=%u /WR=%u\n",
               (unsigned long)w, (unsigned)((w >> 8) & 0xFFFFu),
               (unsigned)(w & 0xFFu),
               (unsigned)((w >> (CPC_IORQ_PIN - CPC_D0_PIN)) & 1u),
               (unsigned)((w >> (CPC_RD_PIN   - CPC_D0_PIN)) & 1u),
               (unsigned)((w >> (CPC_WR_PIN   - CPC_D0_PIN)) & 1u));
    }
}

void cpc_bus_init(void)
{
    /*  One channel for feeding a download into &FBEE's read FIFO. Claimed
        once, armed only while a stream is in flight. */
    dl_dma = dma_claim_unused_channel(true);
    {   /* The status register's feeder: see msr_feed. Configured now,
           started only while the drive holds the loan. */
        ch_msr = dma_claim_unused_channel(true);
        dma_channel_config m = dma_channel_get_default_config((uint)ch_msr);
        channel_config_set_transfer_data_size(&m, DMA_SIZE_32);
        channel_config_set_read_increment(&m, false);
        channel_config_set_write_increment(&m, false);
        channel_config_set_dreq(&m, pio_get_dreq(pio, SM_READ0 + LENT_MSR, true));
        dma_channel_configure((uint)ch_msr, &m,
            &pio->txf[SM_READ0 + LENT_MSR], &msr_feed,
            dma_encode_transfer_count_with_self_trigger(1), false);
    }
    {   /* The data register's stream: see dat_buf. */
        ch_dat = dma_claim_unused_channel(true);
        dma_channel_config d = dma_channel_get_default_config((uint)ch_dat);
        channel_config_set_transfer_data_size(&d, DMA_SIZE_8);
        channel_config_set_read_increment(&d, true);
        channel_config_set_write_increment(&d, false);
        channel_config_set_dreq(&d, pio_get_dreq(pio, SM_READ0 + LENT_DATA, true));
        dma_channel_configure((uint)ch_dat, &d,
            &pio->txf[SM_READ0 + LENT_DATA], dat_buf, 0, false);
    }

    /* Inputs from the CPC. The control lines get pull-ups for the same reason
     * LambdaSpeak 3 needs R1/R2: with no CPC driving them -- on the bench, or
     * with the machine switched off -- three floating CMOS inputs would settle
     * somewhere and the state machines would capture noise all day. */
    for (int i = 0; i < 8; i++)  pio_gpio_init(pio, CPC_D0_PIN + i);
    /* The write watcher only ever reads pins, and an input needs no
       function select -- but its own block must still be told which SM
       owns nothing, so there is nothing to do for it here. */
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
    gpio_init(CPC_ACT_PIN);
    gpio_set_drive_strength(CPC_ACT_PIN, GPIO_DRIVE_STRENGTH_4MA);
    gpio_disable_pulls(CPC_ACT_PIN);   /* a pull would trickle through an LED */
    act_off();                         /* hi-Z, both dark */

    gpio_init(CPC_DIR_PIN);
    gpio_put(CPC_DIR_PIN, 1);
    gpio_set_dir(CPC_DIR_PIN, GPIO_OUT);
    gpio_pull_up(CPC_DIR_PIN);
    pio_gpio_init(pio, CPC_DIR_PIN);
    pio_sm_set_consecutive_pindirs(pio, SM_WRITE, CPC_D0_PIN, 8, false);

    /* The write watcher's FIFO is drained by an interrupt, not the main
       loop: see the note above cpc_write_isr. The /ROMEN handler is left
       disabled and is armed only by a select, since /ROMEN falls on every
       ROM read the machine does and timing one is all that is wanted. */
    gpio_init(ROM_ROMEN_PIN);
    gpio_set_dir(ROM_ROMEN_PIN, GPIO_IN);
    gpio_add_raw_irq_handler(ROM_ROMEN_PIN, romen_isr);
    irq_set_enabled(IO_IRQ_BANK0, true);

    uint off_w = pio_add_program(wpio, &cpc_io_write_program);
    uint off_r = pio_add_program(pio, &cpc_io_read_program);
    read_prog_off = off_r;

    /* Write watcher: samples everything from D0 up, jmp_pin on /WR. */
    pio_sm_config cw = cpc_io_write_program_get_default_config(off_w);
    sm_config_set_in_pins(&cw, CPC_D0_PIN);
    sm_config_set_in_shift(&cw, true, false, 32);   /* shift right, no autopush */
    sm_config_set_jmp_pin(&cw, CPC_WR_PIN);
    pio_sm_init(wpio, SM_WRITE, off_w, &cw);
    pio_sm_set_enabled(wpio, SM_WRITE, true);

    irq_set_exclusive_handler(PIO2_IRQ_0, cpc_write_isr);
    pio_set_irq0_source_enabled(wpio, pis_sm0_rx_fifo_not_empty, true);
    /* Above the audio DMA, which takes the SDK default of 0x80 -- lower
       numbers win on ARM. That is the right way round: this handler exists
       to be prompt and is a few dozen cycles, while the audio handler only
       hands a buffer back and does not care about a microsecond. */
    irq_set_priority(PIO2_IRQ_0, 0x40);
    irq_set_enabled(PIO2_IRQ_0, true);

    /* One hardware alarm, for releasing the ALD latch on time. Claimed so
       nothing else takes it, then driven by register and serviced here --
       the SDK's own alarm path is flash-resident and this runs against the
       CPC's 25 us. */
    ald_alarm = hardware_alarm_claim_unused(false);
    if (ald_alarm >= 0) {
        hw_set_bits(&timer_hw->inte, 1u << ald_alarm);
        irq_set_exclusive_handler(TIMER0_IRQ_0 + ald_alarm, ald_alarm_isr);
        irq_set_priority(TIMER0_IRQ_0 + ald_alarm, 0x40);
        irq_set_enabled(TIMER0_IRQ_0 + ald_alarm, true);
    }

    /* One read responder per port address, jmp_pin on /IORQ. */
    for (uint i = 0; i < N_PORTS; i++) {
        uint sm = SM_READ0 + i;
        pio_sm_config cr = cpc_io_read_program_get_default_config(off_r);
        sm_config_set_in_pins(&cr, CPC_A0_PIN);
        /* Shift LEFT, unlike the write watcher, and the difference matters.
         *
         * The read program does `in pins, 16` and compares the result
         * against the port address put in the FIFO. Shifting right puts
         * incoming data into the ISR's MSBs -- the datasheet is explicit --
         * so `in pins, 16` would leave ISR = addr << 16, and the compare
         * against a plain 0xFBEE could never match. Every read would take
         * the skip branch and the card would answer nothing, ever.
         *
         * The write watcher gets away with shifting right because it does
         * `in pins, 32`: a full-width IN fills the register either way, so
         * the direction is invisible there. That is why this was not caught
         * by reading the two programs side by side -- they look consistent.
         *
         * Found on 2026-10-16, the first time a CPC read the port: it
         * returned the floating bus rather than the status byte. */
        sm_config_set_in_shift(&cr, false, false, 32);
        sm_config_set_out_pins(&cr, CPC_D0_PIN, 8);
        sm_config_set_set_pins(&cr, CPC_DIR_PIN, 1);
        sm_config_set_jmp_pin(&cr, CPC_IORQ_PIN);
        pio_sm_init(pio, sm, off_r, &cr);
        /* Y holds the port this machine answers for. It used to be the
           program's first two instructions; they moved here so the ROM
           responder would fit in the same block. */
        pio_sm_put_blocking(pio, sm, ports[i]);
        pio_sm_exec(pio, sm, pio_encode_pull(false, true));
        pio_sm_exec(pio, sm, pio_encode_mov(pio_y, pio_osr));
        /* And the state machine's own idea of the pin, before it runs: a
         * freshly initialised SM would otherwise drive DIR low the moment it
         * took the pad, which is the direction we have just spent four lines
         * avoiding. */
        pio_sm_set_pins_with_mask(pio, sm, 1u << CPC_DIR_PIN, 1u << CPC_DIR_PIN);
        pio_sm_set_pindirs_with_mask(pio, sm, 1u << CPC_DIR_PIN, 1u << CPC_DIR_PIN);
        pio_sm_set_enabled(pio, sm, true);
    }
}

/*  ---- the two responders on loan to the disc controller -------------- */

/*  Point a read machine at a different address.
 *
 *  Y holds the address, loaded at init by pio_sm_exec, so this is the same
 *  three instructions again -- with the machine stopped, because a mid-cycle
 *  change would have it compare half of one address against half of another,
 *  and because clearing the FIFOs is the point: whatever is queued belongs to
 *  the port it is no longer answering for. */
/*
 *  **On loan, the address goes in the TOP half -- so a starved read serves 0.**
 *  An empty TX FIFO makes `pull noblock` serve X, the sampled address, and
 *  the bus gets its low byte. For &FB7E that is &7E: RQM clear, "not ready",
 *  and every disc ROM polls again -- the design leans on it (1,351 starved
 *  status reads in VDOS 2.0's first session on the 464, all harmless). For
 *  the Vortex pair it is &F6: RQM, DIO, EXM and CB all SET. VDOS 2.0 at
 *  &FBF6 then abandoned the byte it was sending (the boot's SPECIFY lost its
 *  opcode, so E1 was taken for a command) or read the data port early and
 *  got &F7, whose bit 6 it reported as write protection; then it crashed.
 *  2026-11-13, 170 starved data reads where &FB7F had had none.
 *
 *  So a machine lent to the Vortex pair shifts IN to the right: `in pins,
 *  16` then leaves addr << 16 (the reason the speech path shifts LEFT -- see
 *  the init), Y is loaded with port << 16 to match, and a starved read
 *  serves &00 -- RQM clear -- and pushes addr << 16, still above 0xFF, so
 *  fdc_drain_reads() counts it as starved exactly as before. The Amstrad
 *  pair and the speech path shift left, as they always have. */
static void __not_in_flash_func(repoint)(uint k, uint16_t addr)
{
    const uint sm = SM_READ0 + k;
    /*  Only the Vortex pair. The Amstrad pair keeps serving &7E, which has
        CB set as well as RQM clear: Parados tests CB right after taking a
        result byte, and &00 there would read "command over" -- &7E is what
        weeks of AMSDOS and Parados ran on. VDOS tests RQM before anything. */
    const bool top = (addr == FDC_MSR_VORTEX || addr == FDC_MSR_VORTEX + 1u);
    pio_sm_set_enabled(pio, sm, false);
    pio_sm_clear_fifos(pio, sm);
    if (top) hw_set_bits(&pio->sm[sm].shiftctrl, PIO_SM0_SHIFTCTRL_IN_SHIFTDIR_BITS);
    else     hw_clear_bits(&pio->sm[sm].shiftctrl, PIO_SM0_SHIFTCTRL_IN_SHIFTDIR_BITS);
    pio_sm_put_blocking(pio, sm, top ? (uint32_t)addr << 16 : (uint32_t)addr);
    pio_sm_exec(pio, sm, pio_encode_pull(false, true));
    pio_sm_exec(pio, sm, pio_encode_mov(pio_y, pio_osr));
    /*  Back to the top, or it resumes wherever it was stopped -- possibly
     *  half way through driving the bus for the old port. */
    pio_sm_exec(pio, sm, pio_encode_jmp(read_prog_off));
    pio_sm_set_enabled(pio, sm, true);
}

void cpc_bus_fdc_lend(int on)
{
    if (!!on == !!lent) return;
    msr_feed_stop();        /* repoint() loads Y through the same FIFO */
    dat_stop();             /* ...and so must the data stream be still */
    if (on) {
        lent = (1u << LENT_MSR) | (1u << LENT_DATA);
        repoint(LENT_MSR,  FDC_MSR);
        repoint(LENT_DATA, FDC_DATA);
        msr_feed = 0x10u;   /* "wait", until fdc.c publishes a status */
        msr_held = 0xFFu; msr_ever = 0;
        msr_feed_start();
    } else {
        repoint(LENT_MSR,  ports[LENT_MSR]);
        repoint(LENT_DATA, ports[LENT_DATA]);
        lent = 0;
        /*  The speech path's own status has to go back in front of them, or
         *  the first SSA-1 read after the disc is done gets whatever the
         *  controller last left there. */
        status_primed = false;
    }
}

/*  The loan given back from the bus interrupt, the moment the CPC touches
 *  &FBFE or &FAEE -- see fdc_isr_port_seen().
 *
 *  Handing them back from the main loop was a race the speech path mostly
 *  lost. A DK'tronics probe reads &FBFE, writes an allophone 11 us later and
 *  reads again 1 us after that, wanting the busy bit; the main loop comes
 *  round about every 22 us. So the read that asked for the port back went
 *  unanswered (fine: &78 has bit 7 clear, which is "idle"), the write's busy
 *  byte had no responder to go to, and the second read went unanswered too
 *  -- "no synthesiser". Roland in Space and World Pool both, on 2026-11-05,
 *  in DK'tronics mode after loading from the drive.
 *
 *  Both responders get the speech status at once, so a read microseconds
 *  away is answered. &FBEE's copy is the current one: it is never lent, and
 *  the status does not depend on the port in any speech mode. */
void __not_in_flash_func(cpc_bus_fdc_return_now)(void)
{
    if (!lent) return;
    msr_feed_stop();
    dat_stop();
    repoint(LENT_MSR,  ports[LENT_MSR]);
    repoint(LENT_DATA, ports[LENT_DATA]);
    lent = 0;
    const uint8_t s = status_held[0];
    pio_sm_put(pio, SM_READ0 + LENT_MSR,  s);
    pio_sm_put(pio, SM_READ0 + LENT_DATA, s);
    status_held[LENT_MSR] = status_held[LENT_DATA] = s;
}

int cpc_bus_fdc_lent(void) { return lent != 0; }

/*  Both lent responders' FIFOs emptied in place, for the controller's reset
 *  (&F8FF): the status feeder is stopped across it, and cpc_bus_fdc_msr()
 *  then republishes. */
void cpc_bus_fdc_clear_fifos(void)
{
    if (!lent) return;
    msr_feed_stop();
    dat_stop();
    pio_sm_clear_fifos(pio, SM_READ0 + LENT_DATA);
    pio_sm_clear_fifos(pio, SM_READ0 + LENT_MSR);
    msr_held = 0xFFu; msr_ever = 0;     /* the next publish is a change */
}

void __not_in_flash_func(cpc_bus_fdc_msr)(uint8_t msr)
{
    const uint sm = SM_READ0 + LENT_MSR;
    if (!lent) return;
    if (ch_msr >= 0) {
        /*  Fed: unchanged needs nothing, the channel keeps the FIFO full.
         *  Changed: stop it, drop the old copies, aim it at the new value. */
        if (msr_ever && msr == msr_held && msr_feed_on) return;
        /*  **From a "not ready" status, no stop and no clear.**
         *
         *  Stop, clear, start leaves the FIFO empty for ~100 ns, and a read
         *  in that gap is served &00 on the Vortex pair -- which FutureOS's
         *  sector loop (ROM B &FEF0, `jp (hl)` on the status) dispatches to
         *  &FE00 -> &EF7F: the sector given up. Once romen_isr() stopped
         *  starving the main loop (ae40a31) its publishes came often enough
         *  to land there: 12 starved status reads, 4 in sectors, and a
         *  LISP.64K load ending "unexpected end of text", 2026-11-20.
         *
         *  When the old value has RQM clear, a stale copy only ever says
         *  "not ready, poll again" -- harmless to every disc ROM -- so the
         *  channel is simply aimed at the new value: it reads msr_feed on
         *  every transfer, the old copies drain, and the FIFO is never
         *  empty. These are the main loop's changes (10 -> 90, 70 -> F0,
         *  50 -> D0). A change AWAY from a ready status must still drop the
         *  old copies, because a stale RQM invites a transfer; those come
         *  from the bus interrupt 1-2 us after the CPC's own access, while
         *  the CPC's next status read is 4-8 us away. */
        if (msr_ever && msr_feed_on && !(msr_held & 0x80u)) {
            msr_feed = msr;
            msr_held = msr;
            return;
        }
        msr_feed_stop();
        pio_sm_clear_fifos(pio, sm);
        msr_feed = msr;
        msr_feed_start();
        msr_held = msr;
        msr_ever = 1;
        return;
    }
    uint8_t held = msr_held, ever = msr_ever;
    /*  **ONE byte, never four.** For this register staleness is fatal and
     *  starvation is harmless, so it is right to prefer starvation.
     *
     *  Parados sends a command byte like this (disassembled at &C95C):
     *
     *      in a,(c) / add a,a / jr nc,back     ; wait for RQM
     *      add a,a / jr nc,write               ; DIO clear -> write it
     *      pop af / pop af / ret               ; DIO SET -> GIVE UP
     *
     *  It abandons the write if DIO is set, and its caller then waits for
     *  MSR >= C0 for ever. So a single stale D0 queued behind the 80 that
     *  follows the last result byte deadlocks the machine: no command is
     *  written and the status is polled a million times. Four deep meant up
     *  to four chances of that per phase change.
     *
     *  A starved read serves &7E instead (&00 on the Vortex pair, whose
     *  &F6 would have RQM set -- see repoint()) -- RQM clear -- and
     *  BOTH of Parados's loops simply poll again: the sender waits on RQM
     *  before it ever looks at DIO, and the reader wants >= C0. So an empty
     *  FIFO costs a few microseconds and a stale one costs the session.
     *
     *  One byte also means the value the CPC reads is never more than a
     *  single pass old, which is the whole point. */
    if (ever && msr == held) {
        /*  Unchanged: top the FIFO up. Four deep, because the CPC polls this
         *  far faster than the loop comes round -- at one byte a pass it read
         *  &7E instead of a status 850,839 times out of 1,132,003, three
         *  quarters of them, and the machine got less far than it had with a
         *  full FIFO.
         *
         *  Depth was tried at one on the theory that a queued copy could go
         *  stale and deadlock Parados's byte-sender, which abandons a write
         *  if DIO is set. That theory was wrong: the clear below runs in the
         *  same pass that computes the new value, so no stale byte outlives
         *  a change at ANY depth -- the window is one pass either way. Depth
         *  one bought nothing and cost twenty times the starvation.
         *
         *  (What actually fixed that deadlock was set_read_enabled(): a mode
         *  change had DISABLED this responder's neighbour. Two things changed
         *  in one go and the credit went to the wrong one.) */
        while (!pio_sm_is_tx_fifo_full(pio, sm)) pio_sm_put(pio, sm, msr);
        return;
    }
    /*  Changed: the queued copies are the OLD value, and a CPC waiting on
     *  RQM or DIO must not see them. Drop them and refill now.
     *
     *
     *  The clear empties the RX FIFO as well -- it toggles FJOIN_RX -- so it
     *  throws away the record of the reads since the last drain. That made
     *  the starve count read `1` out of 2150 and look like proof. The main
     *  loop's path needs nothing extra: fdc_tick() calls fill_data(), which
     *  drains, immediately before it publishes. Draining HERE was tried and
     *  was wrong, because this also runs in the bus watcher's interrupt
     *  (fdc_isr_after_data_read), and then the ISR and the main loop were
     *  both popping the same RX FIFO and bumping the same counters. */
    pio_sm_clear_fifos(pio, sm);
    while (!pio_sm_is_tx_fifo_full(pio, sm)) pio_sm_put(pio, sm, msr);
    msr_held = msr;
    msr_ever = 1;
    (void)held; (void)ever;
}

/*  Put the one byte the controller has ready in front of the data responder.
 *
 *  ONE, although the FIFO is four deep, and the loop below stops after one
 *  because fdc_data_ready() goes false as soon as a byte is staged. Filling
 *  it four deep was tried first and hung the CPC: queueing a byte means
 *  advancing the controller, the Main Status Register comes out of the same
 *  state, and so the status announced "command finished" while the result
 *  bytes sat unread. fdc.c has the measurement -- 1,467,412 status polls and
 *  zero reads of the data register.
 *
 *  What makes one byte enough is a ratio measured long before this code
 *  existed: a CPC polls the status about thirty times per data byte, 63,851
 *  against 2,085 in a single CAT. Each of those polls is a pass of the main
 *  loop in which the next byte can be staged. */
/*  Reads the lent machines completed, and how many of those were served
 *  from an empty FIFO.
 *
 *  The speech path's drains now skip a lent machine, so somebody has to
 *  collect these or the RX FIFO fills and the events are lost -- and they are
 *  the most valuable number on this path. A machine that answers from an
 *  empty TX FIFO serves X, the address it sampled, and pushes it back, so a
 *  pushed value above 0xFF is a starved read: the CPC got &7E/&7F, or &00
 *  on the Vortex pair (repoint()) -- "not ready" from the status port, junk
 *  in the middle of a sector from the data port. */
static uint32_t fdc_rd[2], fdc_rd_starved[2];

void cpc_bus_fdc_counts(uint32_t *msr_reads, uint32_t *msr_starved,
                        uint32_t *data_reads, uint32_t *data_starved)
{
    if (msr_reads)    *msr_reads    = fdc_rd[0];
    if (msr_starved)  *msr_starved  = fdc_rd_starved[0];
    if (data_reads)   *data_reads   = fdc_rd[1];
    if (data_starved) *data_starved = fdc_rd_starved[1];
}

static void __not_in_flash_func(fdc_drain_reads)(void)
{
    static const uint which[2] = { LENT_MSR, LENT_DATA };
    for (unsigned j = 0; j < 2; j++) {
        const uint sm = SM_READ0 + which[j];
        while (!pio_sm_is_rx_fifo_empty(pio, sm)) {
            /*  32 bits: a starved read pushes the address (addr << 16 on
             *  the Vortex pair, see repoint()); a byte the stream wrote is
             *  replicated in all four lanes (see dat_buf). */
            const uint32_t sv = pio_sm_get(pio, sm);
            fdc_rd[j]++;
            if (sv > 0xFFu && sv != (sv & 0xFFu) * 0x01010101u) fdc_rd_starved[j]++;
        }
    }
}

/*  Drained first, because the clear empties the RX FIFO too (it toggles
 *  FJOIN_RX) and would take the record of the last reads with it. */
void __not_in_flash_func(cpc_bus_fdc_drop_data)(void)
{
    if (!lent) return;
    dat_stop();
    fdc_drain_reads();
    pio_sm_clear_fifos(pio, SM_READ0 + LENT_DATA);
}

/*  The stream's count first, then the FIFO: a word moving between the two
 *  reads is counted twice, never not at all, and zero is always exact. */
unsigned __not_in_flash_func(cpc_bus_fdc_data_level)(void)
{
    if (!lent) return 0;
    const unsigned left = dat_live ? (unsigned)dma_hw->ch[ch_dat].transfer_count : 0u;
    return left + pio_sm_get_tx_fifo_level(pio, SM_READ0 + LENT_DATA);
}

int cpc_bus_fdc_streaming(void)
{
    return dat_live && dma_hw->ch[ch_dat].transfer_count != 0;
}

int cpc_bus_fdc_stream(const uint8_t *src, unsigned n)
{
    if (!lent || ch_dat < 0 || !n || n > sizeof dat_buf) return 0;
    if (cpc_bus_fdc_streaming()) return 0;
    memcpy(dat_buf, src, n);
    hw_set_bits(&dma_hw->ch[ch_dat].al1_ctrl, DMA_CH0_CTRL_TRIG_EN_BITS);
    dma_channel_set_read_addr((uint)ch_dat, dat_buf, false);
    dat_live = true;
    dma_channel_set_trans_count((uint)ch_dat, n, true);
    return 1;
}

void cpc_bus_fdc_fill_data(void)
{
    const uint sm = SM_READ0 + LENT_DATA;
    if (!lent) return;
    fdc_drain_reads();
    if (cpc_bus_fdc_streaming()) return;    /* a run is still going out */
    if (fdc_stream_next()) return;          /* the next run, by DMA     */
    while (!pio_sm_is_tx_fifo_full(pio, sm)) {
        if (!fdc_data_ready()) break;   /* nothing to hand over yet */
        pio_sm_put(pio, sm, fdc_next_byte());
    }
}

/*  Hand the rest of a download to the DMA, and take it back again.
 *
 *  Disarming waits for the channel to be genuinely idle before the caller
 *  touches the FIFO, for the same reason the audio path has to: a channel
 *  that is still mid-transfer will write one more byte after you think you
 *  have stopped it. This one has no chaining, so there is no second channel
 *  to be triggered by the abort -- which is the trap the mixer's ping-pong
 *  fell into. */
static void dl_dma_stop(void)
{
    if (!dl_dma_live) return;
    dl_dma_live = false;
    dma_channel_abort(dl_dma);
    while (dma_channel_is_busy(dl_dma)) tight_loop_contents();
}

static void dl_dma_arm(void)
{
    const uint8_t *src = ls4_proto_dl_ptr();
    const uint32_t n   = ls4_proto_dl_left();
    if (!src || !n || dl_dma < 0) return;

    dma_channel_config c = dma_channel_get_default_config(dl_dma);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_8);
    channel_config_set_read_increment(&c, true);
    channel_config_set_write_increment(&c, false);
    /*  Paced by the state machine itself: one byte per slot that frees up in
        its TX FIFO, so the FIFO is as full as the reader allows and never
        waits on us. */
    channel_config_set_dreq(&c, pio_get_dreq(pio, SM_READ0, true));
    dma_channel_configure(dl_dma, &c, &pio->txf[SM_READ0], src, n, true);
    dl_dma_live = true;
    dl_dma_gen  = ls4_proto_dl_gen();
}

/*  Whether a read-advanced sequence was in flight last pass, and which
    stream was last loaded onto the bus. File scope because the read loop
    near the top of cpc_bus_poll() needs them as well as the refill below. */
static bool     was_pending;
static uint32_t dl_gen_seen;

/*  Progress counters for the firmware's hang recorder (firmware/hangrec.c):
 *  the bus interrupt says the CPC is on, a poll says the main loop -- or a
 *  long job that keeps the bus served, like an upload -- is moving. */
volatile uint32_t cpc_bus_isr_runs, cpc_bus_polls;

void cpc_bus_poll(void)
{
    cpc_bus_polls++;
    /* Writes the state machine caught. */
    /* A full FIFO on arrival means cycles were discarded before we looked.
       It should now be rare; it was constant when every memory write came
       through here. */
    if (pio_sm_get_rx_fifo_level(wpio, SM_WRITE) >= 4) seen_full++;

    while (wq_tail != wq_head) {
        uint32_t w = wq[wq_tail];
        const bool primed = wq_primed[wq_tail];
        wq_tail = (wq_tail + 1u) & (WQ_N - 1u);
        seen[seen_at] = w; seen_at = (seen_at + 1) % SEEN_N; seen_total++;
        uint8_t  data = w & 0xFF;
        uint16_t addr = (w >> 8) & 0xFFFF;
        bool     iorq = (w >> (CPC_IORQ_PIN - CPC_D0_PIN)) & 1;

        if (iorq) continue;                          /* memory write, not ours */
        /* An I/O read trips the same /IORQ trigger: /WR is already high, so
           the program flushes on its first pass. The read responders handle
           those, so drop them here -- except that the disc controller has to
           KNOW about a read of its data register even when something else
           answered it, because that is what advances its phase. See
           fdc_bus_read_seen(). */
        if ((w >> (CPC_WR_PIN - CPC_D0_PIN)) & 1u) {
            fdc_bus_read_seen(addr);
            continue;
        }

        if ((addr >> 8) == 0xFF) {          /* &FFxx: an Amdrum sample */
            ls4_proto_amdrum(data);
            write_count++;
            continue;
        }

        /*  &F8FF is the CPC's generic peripheral reset and AMSDOS writes it
         *  once at boot. MORE THAN ONE device answers it, so it must not be
         *  dispatched like an address that belongs to somebody: the
         *  controller is reset here and the write then falls through to
         *  PlayCity, which resets its chips and claims it.
         *
         *  And the card drops a half-sent command, an upload, a |SPO line
         *  or an unread reply, which it would otherwise keep through the
         *  CPC's reset -- but not MIDI, echo or serial mode (c61e6ee). See
         *  ls4_proto_cpc_reset() for why that much and no more. */
        if (addr == 0xF8FFu) {
            fdc_bus_reset();
            const char *left = ls4_proto_cpc_reset();
            if (left) printf("cpc reset: left %s\n", left);
        }

        /*  PlayCity: six more AY channels on &F8xx/&F9xx. Every one of its
         *  ports is write-only, so it needs nothing from the read path and
         *  no PIO state machine -- it rides on this watcher, which already
         *  catches every I/O write with its full address. Returns 0 for an
         *  address that is not its own, so nothing else is disturbed. */
        if (playcity_bus_write(addr, data)) { write_count++; continue; }

        /*  The disc controller, write half. Command and parameter bytes to
         *  &FB7F and the motor at &FA7E, straight into upd765.c. It answers
         *  no reads yet, so the CPC sees nothing change -- this records the
         *  command stream so it can be checked against the MAME captures
         *  before anything starts driving the bus. */
        if (fdc_bus_write(addr, data)) { write_count++; continue; }

        /* The upper-ROM select never reaches here any more -- cpc_write_isr
           acts on it the moment the PIO catches it, because the CPC reads
           the ROM microseconds later. This only counts it. */
        if (!(addr & 0x2000u)) { write_count++; continue; }
        for (uint i = 0; i < N_PORTS; i++) {
            if (addr == ports[i]) {
                plog_put((uint16_t)(0x100u | data));
                ls4_proto_write(data); write_count++; act_blip(true);
                /*  The write has been dealt with, whatever it turned out to
                 *  be, so it is no longer outstanding.
                 *
                 *  This is the authoritative place to say so, and it has to
                 *  be here rather than in the paths that consume a byte. The
                 *  interrupt sets that flag on *any* matched write, because at
                 *  interrupt time it cannot know an allophone from a control
                 *  byte -- but only the allophone paths cleared it. So typing
                 *  OUT &FBEE,&E2 to pick a mode left it set for good: SBY then
                 *  reported busy forever, an idle SSA-1 read &3F instead of
                 *  &BF, and the demo disk said "SSA1 not operational" again.
                 *  The emulation modes failed the same way, which is what gave
                 *  it away -- one stuck flag, two modes, one cause.  */
                sp0256_ald_pending = 0u;
                /* The status just changed, and up to four bytes of the OLD
                   one are sitting in each responder's TX FIFO waiting to be
                   handed out. They are pre-loaded so a read can be answered
                   inside the bus cycle, but that makes every answer up to
                   four reads stale -- and a caller that writes an allophone
                   and immediately polls for BUSY gets an idle byte queued
                   before its write, and concludes nothing reacted. Throw
                   them away; cpc_bus_poll refills below with the new value. */
                /*  Unless the write ISR primed them, and then they are not
                 *  old at all. The ISR put the busy byte there the instant
                 *  the write landed, and the latch alarm replaced it with
                 *  the taken byte 12 us later -- the bytes Roland in Space's
                 *  second and third reads exist to check. This clear was
                 *  written before either, and it ran a pass later, so it
                 *  threw the taken byte away and left the port EMPTY until
                 *  the refill further down. The third read, 30 us after the
                 *  write, landed in that gap often enough: it was served
                 *  &EE, AND &C0 gave &C0 where the game wanted 0, and it
                 *  played silently -- then spoke after a reset, because the
                 *  gap is the length of a main-loop pass. Caught by the
                 *  speech-port trace on 2026-11-04: L 3f tx=4, then the read
                 *  at tx=0, then the main loop's refill. */
                /*  Nor when a LATER write still in the queue was answered by
                 *  the interrupt: the FIFO then holds that answer, not stale
                 *  status. FutureOS writes &F3 and its seconds getter 9 us
                 *  apart; the interrupt answered the getter, and this clear,
                 *  draining the &F3 a moment later, wiped the answer before
                 *  the CPC's IN -- its seconds and minutes glitched. */
                /*  Skipped over a fresh answer: then the refill below must
                    redo it once the guard has passed, so the copies queued
                    before this write still go. */
                if (!primed && !later_primed() && !clear_speech_unless_primed())
                    status_primed = false;
                break;
            }
        }
    }

    /* Only the ports the current mode actually owns may answer.
     *
     * LambdaSpeak 3's CPLD decodes them separately:
     *
     *   oSPEECH_READ_SPO_SSA1      = (&FBEE | &FAEE) & read & ssa1_spo256
     *   oSPEECH_READ_SPO_DKTRONICS =  &FBFE          & read & dk_spo256
     *
     * so in SSA-1 mode a read of &FBFE is left high-impedance and the CPC
     * sees 0xFF, and in DK'tronics mode the same is true of &FBEE/&FAEE.
     * This firmware answered all three in every mode, which is a card
     * present at both addresses at once -- and a detection routine that
     * looks for its own synthesiser at one port and nothing at the other
     * concludes the hardware is wrong. Amstrad's own SSA-1 demo does
     * exactly that: 64 reads, not one write, then "SSA1 not operational".
     *
     * Disabling the state machine is how a port is made silent: nothing
     * drives the bus, so it floats, which is what high-impedance means. */
    {
        static uint8_t last_mode = 0xFF;
        const uint8_t m = ls4_proto_mode();
        if (m != last_mode) {
            last_mode = m;
            /*  The emulation modes belong here too, and did not until
             *  2026-10-21. &ED is an SSA-1 as far as the CPC is concerned,
             *  so it must own exactly what an SSA-1 owns -- &FBEE and its
             *  &FAEE mirror, and nothing at &FBFE. Answering all three put
             *  a card at both addresses at once, which is the same fault
             *  that made Amstrad's own demo say "SSA1 not operational", and
             *  it is why Roland in Space played silently in &ED while
             *  working perfectly in &E2. */
            const bool ssa1 = (m == LS4_MODE_SSA1_SP0 || m == LS4_MODE_SSA1_EMU);
            const bool dk   = (m == LS4_MODE_DK_SP0   || m == LS4_MODE_DK_EMU);
            /*  DK'tronics ran their SP0256 from a 4 MHz crystal, not the
                usual 3.12 -- 28% faster, and audibly so.
             *
             *  Keyed on the SP0 mode alone, not on `dk`: widening that flag
             *  to cover &EC for the port decoding also dragged the sample
             *  rate with it, and in the emulation modes DECtalk does the
             *  speaking, so retuning the core there means nothing.
             *
             *  Worth knowing why this is easy to miss from the CPC side:
             *  DKSPEECH.ROM speaks perfectly well in &E2. Writes are
             *  accepted on all three ports, so its allophones reach the core
             *  whatever mode is selected -- at the SSA-1's 10 kHz, with
             *  &FBFE dead. It only sounds like a DK'tronics card once &E1
             *  has actually been asked for. */
            audio_mix_set_sp0256_hz(m == LS4_MODE_DK_SP0 ? 12820u : 10000u);
            for (uint i = 0; i < N_PORTS; i++) {
                /* ports[] is { &FBEE, &FAEE, &FBFE } */
                const bool own = (ssa1 || dk) ? ((i < 2) ? ssa1 : dk) : true;
                set_read_enabled(SM_READ0 + i, own);
            }
            speech_needs = (uint8_t)((ssa1 ? 1u : 0u) | (dk ? 2u : 0u));
            /* Disabling a state machine does not empty its FIFO, so whatever
               the previous mode queued is still there -- and the new mode
               reports its bits differently. Force a clean refill. */
            status_primed = false;
        }
    }

    /* Each read responder pushes a word when the CPC has taken a byte. That
     * is what advances a getter or a download -- the bus cycle itself,
     * rather than a timer on either side. */
    const bool midi_mode = ls4_proto_mode() == LS4_MODE_MIDI;
    /*  A sequence that exists but is not on the bus yet: the writes above
     *  have just set it up -- ls4_proto_write() runs a getter the moment its
     *  last parameter lands -- and the refill further down is what loads it.
     *  Every read waiting here was therefore served something else, the
     *  status or the ISR's primed busy byte, and must not count as a step.
     *
     *  The transition drain below already said this, but it runs AFTER this
     *  loop, so it only ever saw reads that arrived in between. A read that
     *  came in before was applied here: the getter's leading 0 counted as
     *  taken, the DMA started at the value, and an SP0256-mode reader --
     *  which waits for the 0 and takes the byte after it -- found the
     *  trailing 0 instead and read past the end of the reply: &EE. Mike saw
     *  it as the CPC's "sun", character 238, in place of a label's first
     *  letter in |FLASHDISCS. */
    const bool fresh = (ls4_proto_read_pending() && !was_pending) ||
                       ls4_proto_dl_gen() != dl_gen_seen;
    for (uint i = 0; i < N_PORTS; i++) {
        uint sm = SM_READ0 + i;
        if (is_lent(i)) continue;   /* on loan to the disc controller */
        while (!pio_sm_is_rx_fifo_empty(pio, sm)) {
            const uint16_t served = (uint16_t)pio_sm_get(pio, sm);
            /* Which port, not just that a read happened: we answer three
               and a real SSA-1 answers one, so a probe that checks for
               something at &FBEE and nothing at &FBFE would fail here. */
            plog_put((uint16_t)(0x200u | i));
            trc_put('R', served, (uint8_t)i);
            /*  A starved read must not advance anything.
             *
             *  `pull noblock` on an empty TX FIFO copies X into OSR, and X
             *  holds the sampled address -- so the CPC was handed &EE, not
             *  our byte. Counting that as a step of a getter or a download
             *  is how a sequence completes without the CPC ever seeing it.
             *
             *  BASIC makes this certain rather than unlikely. WAIT and a
             *  polling loop read the port in tight machine code, many times
             *  faster than this loop refills it, so most of their reads
             *  starve. RTC.BAS span for ever in
             *
             *      g=r:r=INP(&FBEE):IF r<>255 THEN 1440
             *
             *  because the value, the 255 sentinel and the tail had all been
             *  consumed by reads that returned &EE. The PIO already reports
             *  what it served, which is what makes this knowable at all --
             *  see the `mov isr, osr` in cpc_bus.pio, added so a trace could
             *  tell a good answer from a starved one. */
            /*  The served-word test only applies to bytes this loop put
                there. The DMA writes 8 bits at a time into a 32-bit FIFO
                register and does NOT leave the upper bits clear, so a
                perfectly good streamed byte comes back above 0xFF and looks
                starved -- and rejecting it blocked the read event, so the
                stream froze on its first byte with 262002 "starved" reads
                counted.

                The answer to that was "while the DMA owns the FIFO a read
                cannot starve by construction, so trust it", and that was
                wrong. The card's own trace said so: reads came back as the
                sampled port address, `fbee`, with the DMA live. Trusting one
                advances the stream without handing the CPC a byte, so it ends
                one read early -- and the teardown below then clears a FIFO
                that still holds the last byte and refills it with status.
                The vector head read that status as its final allophone, and
                its sayhook masks with #3F, which turns every SP0256-mode
                status byte (3F, 7F, BF, FF) into allophone 63, BB2: a voiced
                plosive left sustaining at the end of every sentence. "THERE.!"
                said "there" and then hummed.

                The two cases are distinguishable, and the PIO hands over
                exactly what is needed. A starved read serves X, the address
                it sampled, so it comes back equal to the port. A byte the DMA
                put there comes back duplicated into both halves -- aa -> aaaa,
                04 -> 0404 -- which can never equal the port, whose halves
                differ. So compare against the port rather than against
                0xFF. */
            const bool dma_fed = dl_dma_live && i == 0;
            const bool starved = dma_fed ? (served == (uint32_t)ports[i])
                                         : (served > 0xFFu);
            if (starved) {
                rd_starved++;
            } else if (fresh) {
                rd_predated++;              /* see `fresh` above */
            } else {
                ls4_proto_read_event_at(ports[i]);
                if (midi_mode) midi_read_seen = true;
            }
            act_blip(false);
        }
    }

    /*  A stream the CPC has taken all of, whatever the count says.
     *
     *  Every read is reported with `push noblock` into a four-deep RX FIFO,
     *  and a main-loop pass long enough for five reads loses the fifth
     *  report. Then the count stops one short of the end: the DMA has handed
     *  over every byte, the CPC has read every byte, and the card still waits
     *  for the last one to be taken. It never is -- each further read finds
     *  the FIFO empty, serves &EE, and a starved read rightly advances
     *  nothing. The port is wedged on &EE until something starts a new
     *  stream: Mike read INP(&FBEE) = 238 five times running, and Roland in
     *  Space found no SSA-1. A |LOADFLASHDISC wait did it, polling the card
     *  while flashdisc.c spent milliseconds a pass copying into PSRAM.
     *
     *  The DMA finished and the FIFO empty, with the RX reports above all
     *  applied, means exactly "everything was taken". A report still in
     *  flight for the last byte lands on no stream, which is harmless. */
    /*  And the report FIFO empty too. A report still waiting there is not
     *  lost -- the next pass applies it and the stream closes normally --
     *  and finishing early for it would count a late report as a lost one,
     *  so the counter below would claim more than it knows. */
    /*  And only the stream the DMA was armed for. A new reply set up by this
     *  pass's drain is not on the bus yet -- it is armed further down -- and
     *  the DMA still live here is the LAST one's, long finished. Judging the
     *  new reply by the old channel finished it before the CPC saw a byte:
     *  |BIGCLOCK asks the hour the instant the seconds answer, so every
     *  other second the hour came back as the getter's 255 -- drawn as a
     *  block of arrows and a 5. This counter read 1098 that evening. */
    if (dl_dma_live && dl_dma_gen == ls4_proto_dl_gen() &&
        !dma_channel_is_busy(dl_dma) &&
        pio_sm_is_tx_fifo_empty(pio, SM_READ0) &&
        pio_sm_is_rx_fifo_empty(pio, SM_READ0) && ls4_proto_dl_left()) {
        ls4_proto_dl_finish();
        rd_healed++;
    }

    /* Refill. While a sequence is in flight only ONE byte may be queued: a
     * deeper queue would hand the CPC stale copies of a value that has
     * already been superseded.
     *
     * Outside a sequence the FIFO is filled instead, because the CPC can read
     * back-to-back faster than this poll loop comes round: two consecutive
     * IN A,(C) on a 4 MHz Z80 are closer together than one iteration here, and
     * a state machine that finds its TX FIFO empty stalls in `pull` without
     * driving the bus, so the CPC reads the floating bus instead of us.
     *
     * But a full FIFO is only safe while the byte does not change, and this
     * one does: SBY and /LRQ move as speech starts and stops. The first
     * version of this filled the FIFO unconditionally, on the reasoning that
     * "when nothing is in flight the byte is the same every time". It is not.
     * The boot greeting speaks 26 allophones, during which the status byte is
     * the busy value; four copies of it went into the FIFO and stayed there,
     * because the refill below only tops up a FIFO that is not already full.
     * Speech ended, this function started returning 0xBF, and the CPC went on
     * being handed the stale 0x3F. Amstrad's own SSA-1 demo tests
     *
     *     IF INP(&FBEE) AND &C0 <> &80 THEN "SSA1 not operational"
     *
     * which 0x3F fails, so the demo and Roland in Space both gave up before
     * speaking a word -- while DKSPEECH.ROM worked throughout, because it
     * polls in a tight loop while speaking and so drains the stale bytes
     * itself, and looks only at the busy bit in any case.
     *
     * So: keep the deep FIFO, but throw it away the moment the value changes.
     * Clearing takes the RX FIFO with it, and that is not free. It was once:
     * read_event() was a no-op in this branch by definition, because
     * !read_pending() was exactly the condition under which it returned
     * immediately, so the most a clear could cost was an activity blip. MIDI
     * mode broke that -- a read of &FBEE is what drops the byte just taken,
     * and it arrives here, outside read_pending(). A clear that swallowed one
     * would hand the CPC the same MIDI byte twice. So the clear path drains
     * first, and recomputes the status if the drain turned anything up.
     */
    amdrum_live = ls4_proto_wants_direct_audio() != 0;
    {   /* Keep the interrupts' copies current; they must not call out. */
        uint8_t b, t;
        if (ls4_proto_status_ald(&b, &t)) { ald_busy_byte = b; ald_taken_byte = t; }
        else                              { ald_busy_byte = 0; ald_taken_byte = 0; }
        getter_fast = (uint8_t)(ls4_proto_fast_getters() ? 1 : 0);
    }
    /*  Whether a read-advanced sequence is in flight, and whether it was
        last time round: the transition is what matters. */
    const bool pending = ls4_proto_read_pending();

    const uint32_t gen0 = ald_gen;
    uint8_t status[N_PORTS];
    for (uint i = 0; i < N_PORTS; i++) status[i] = ls4_proto_status_at(ports[i]);
    if (ald_gen != gen0) {
        /* The write ISR primed the FIFOs while this was being computed, so
           `status` predates the write. Leave it; the next pass is 4.43 us
           away and the CPC's own follow-up read is 25 us away. */
    } else if (pending) {
        /*  The deep FIFO is still holding copies of whatever was being
            served before the sequence started, and they have to go.
            
            Every one of them would otherwise be read as a step of the
            sequence: a read returns a stale byte AND advances the getter,
            so four stale copies consume the value, the 255 sentinel and the
            tail before the CPC has seen any of them. The clock getters did
            exactly that -- INP() returned the mode's READY byte for ever
            and RTC.BAS span in its sentinel loop.
            
            Keyed on the transition into a sequence, which is the only time
            there is anything stale to drop. This was keyed on
            `status_primed` and that is not the same thing: it is false
            whenever the previous pass served a sequence, so the clear was
            skipped exactly when a second getter followed a first.

            Drain before clearing, for the reason in the comment above. */
        if (!was_pending) {
            /*  Drain them, and do NOT advance anything with them.
             *
             *  Every read in this RX FIFO happened while the previous pass's
             *  four status copies were the only thing loaded -- the sequence
             *  did not exist yet -- so each was served a status byte, and
             *  feeding it to ls4_proto_read_event_at() would step a sequence
             *  that byte was never part of. Clearing the stale copies was
             *  only half of it; this is the other half.
             *
             *  Written for the BB2 at the end of the vector head's intro, and
             *  it was NOT the cause of that: the counter below has never left
             *  zero on the card, because the window is one 4.43 us pass and
             *  the head's poll does not often land inside it. The cause was
             *  the starvation gate above. This stays because the reasoning
             *  holds on its own -- a read answered with a status byte is not
             *  a step of anything -- and because the counter says when it
             *  ever does happen. */
            for (uint i = 0; i < N_PORTS; i++) {
                uint sm = SM_READ0 + i;
                if (is_lent(i)) continue;   /* on loan to the disc controller */
                while (!pio_sm_is_rx_fifo_empty(pio, sm)) {
                    const uint16_t sv = (uint16_t)pio_sm_get(pio, sm);
                    trc_put('R', sv, (uint8_t)i);
                    if (sv > 0xFFu) rd_starved++;       /* served the address */
                    else            rd_predated++;
                }
                clear_read_fifos(sm);
            }
            /* No read event was applied, so `status` cannot have gone stale. */
            status_primed = false;    /* the deep copies are gone; re-prime */
        }
        /*  A handshake value is replicated, everything else is not.
         *
         *  &C7 means one command, one read, one value, and the value cannot
         *  change until that read happens -- so filling the FIFO with copies
         *  of it cannot serve anything stale, and it makes a starved read
         *  impossible. That matters because the CPC can read far faster than
         *  this loop refills: BASIC's INP in a tight loop, and WAIT, both
         *  outrun it easily, and a starved read hands back &EE. One byte at
         *  a time was a race the CPC usually lost.
         *
         *  The multi-step sequences still get one byte at a time, because
         *  their value changes at every step and a copy would be stale the
         *  moment it was taken. */
        /*  A different stream from last pass? Then whatever the last one left
            queued has to go, and that is not the same test as "a sequence has
            just started".
            
            A stream's bytes sit in the TX FIFO ahead of the reader, so a
            caller that stops one byte early leaves one queued, and the next
            stream lines up behind it -- after which every read hands back the
            previous stream's data, for ever. RTC.BAS read temperature, hours,
            minutes where it wanted hours, minutes, seconds. The generation
            counter is the only thing that distinguishes the two cases, since
            the old stream never finished and so `pending` never went false. */
        const uint32_t gen = ls4_proto_dl_gen();
        if (gen != dl_gen_seen) {
            dl_gen_seen = gen;
            dl_dma_stop();
            for (uint i = 0; i < N_PORTS; i++) {
                uint sm = SM_READ0 + i;
                if (is_lent(i)) continue;   /* on loan to the disc controller */
                /* Reads already taken belong to the stream that is going, not
                   to the one arriving, so they are dropped rather than applied
                   -- the same reasoning as the transition drain below. */
                while (!pio_sm_is_rx_fifo_empty(pio, sm)) {
                    const uint16_t sv = (uint16_t)pio_sm_get(pio, sm);
                    trc_put('R', sv, (uint8_t)i);
                    rd_predated++;
                }
                clear_read_fifos(sm);
            }
            status_primed = false;
        }

        /*  A stream goes to the DMA; everything else the loop still serves. */
        if (!dl_dma_live && ls4_proto_dl_left()) dl_dma_arm();

        const bool hs = ls4_proto_handshake() != 0;
        for (uint i = 0; i < N_PORTS; i++) {
            uint sm = SM_READ0 + i;
            if (is_lent(i)) continue;   /* on loan to the disc controller */
            uint8_t b;
            if (dl_dma_live && sm == SM_READ0) continue;   /* the DMA owns it */
            /*  A download is a stream of bytes that are already known, so
                keep the FIFO full of them in order. The FIFO's level is how
                many have been queued but not yet taken, so `dl_off + level`
                is the next one to load -- and every read advances dl_off by
                one, which keeps that true.

                This is what a fast reader needs. The &E9 reply is read back
                by a ROM in tight machine code, far quicker than this loop
                comes round, so one byte at a time meant it read the port
                dry and got &EE: the vector head stalled mid-word and its
                last allophone rang on. Starving cannot happen while the
                FIFO is kept ahead of the reader. */
            uint32_t lvl = pio_sm_get_tx_fifo_level(pio, sm);
            while (!pio_sm_is_tx_fifo_full(pio, sm) &&
                   ls4_proto_dl_peek(lvl, &b)) {
                pio_sm_put(pio, sm, b);
                lvl++;
            }
            if (lvl) continue;              /* a stream is being served */

            if (hs) {
                while (!pio_sm_is_tx_fifo_full(pio, sm)) pio_sm_put(pio, sm, status[i]);
            } else if (pio_sm_is_tx_fifo_empty(pio, sm)) {
                pio_sm_put(pio, sm, status[i]);
            }
        }
    } else {
        /*  The sequence is over: take &FBEE's FIFO back before anything else
            touches it, or the DMA writes one more byte over the status. */
        dl_dma_stop();

        /*  MIDI IN is not in the read_pending branch above, deliberately.
            A sequence served one byte at a time can starve, and a starved
            read serves the low byte of the port address -- &FE for &FBFE,
            which a caller polling for "is a byte waiting" reads as yes, and
            &EE for &FBEE, which is a Channel Pressure status byte in the
            middle of someone's note stream. The deep FIFO cannot starve.
            What it can do is hand over one stale copy in the ~10 us (once 4.43)
            before this loop comes round again, and the CPC cannot get back
            that fast: IN A,(C) alone is 3 us on a gate-array-stretched 464,
            a poll-then-fetch pair twice that -- to re-measure at ~10 us. */
        bool changed = !status_primed || midi_read_seen;
        /*  Not the lent ports: the disc controller serves those, nothing
            here updates their held copy, and comparing it anyway made every
            pass a "change" while the status differed from what it was when
            they were lent -- the whole of an utterance -- so the port was
            cleared and refilled each time round, with the CPC polling it. */
        for (uint i = 0; i < N_PORTS; i++)
            if (!is_lent(i) && status[i] != status_held[i]) changed = true;
        bool cleared = true;
        if (changed) {
            /* Drain, recompute, then clear -- in that order; see above. */
            bool late = false;
            for (uint i = 0; i < N_PORTS; i++) {
                uint sm = SM_READ0 + i;
                if (is_lent(i)) continue;   /* on loan to the disc controller */
                while (!pio_sm_is_rx_fifo_empty(pio, sm)) {
                    const uint16_t sv = (uint16_t)pio_sm_get(pio, sm);
                    trc_put('R', sv, (uint8_t)i);
                    /* Same test as the ISR's: only the port's own address
                       is a starved read. A byte the DMA left behind must
                       still advance the stream, or it ends late and never
                       closes. */
                    if (sv > 0xFFu && sv == ports[i]) { rd_starved++; continue; }
                    if (sv > 0xFFu && !dl_dma_live)   { rd_starved++; continue; }
                    ls4_proto_read_event_at(ports[i]);
                    late = true;
                }
            }
            if (late)
                for (uint i = 0; i < N_PORTS; i++)
                    status[i] = ls4_proto_status_at(ports[i]);
            trc_put('M', status[0], 0);            /* main loop reloaded them */
            cleared = clear_speech_unless_primed();
        }
        for (uint i = 0; i < N_PORTS; i++) {
            uint sm = SM_READ0 + i;
            if (is_lent(i)) continue;   /* on loan to the disc controller */
            while (!pio_sm_is_tx_fifo_full(pio, sm)) pio_sm_put(pio, sm, status[i]);
            if (cleared) status_held[i] = status[i];
        }
        /*  **A skipped clear is retried, not forgotten.** Marking the status
         *  held after a skip left the interrupt's copies in the FIFO for good:
         *  |SSA1's own write is primed as busy, the mode change wants a clear
         *  within 50 us of it, and the four busy bytes stayed -- so Roland in
         *  Space's probe, which reads idle first, read busy and gave up. It
         *  spoke one time in three or four, 2026-11-20. Left unprimed, the
         *  next pass after the guard clears and refills as before. */
        status_primed  = cleared;
        midi_read_seen = false;
    }
    was_pending = pending;
}

/*  Replay Roland in Space's detection handshake against ourselves, in every
 *  mode that answers it.
 *
 *  The game writes an allophone and reads the status twice, at about 4 us and
 *  about 25 us. Those are too tight to judge on a CPC and too tight for the
 *  main loop to serve, so this walks the same timeline here and prints what
 *  the CPC would have been handed, for all four speech modes:
 *
 *      SSA-1 SP0    bf -> 7f -> 3f      masked  80 -> 40 -> 00
 *      DK SP0       7f -> bf -> 3f              40 -> 80 -> 00   (bits swap)
 *      SSA-1 Emu    80 -> 40 -> 00
 *      DK Emu       40 -> 80 -> 00
 *
 *  It no longer queues an allophone. It used to, which perturbed the speech
 *  core -- it left one sitting in the queue and the latch timestamp set -- and
 *  that polluted a measurement the following day. The latch flag alone is
 *  what the handshake turns on, so setting that is the whole of the setup, and
 *  it is cleared again at the end.  */
void cpc_bus_ald_test(void)
{
    static const struct { uint8_t cb; const char *name; } m[] = {
        { LS4_CB_SSA1_SP0, "SSA-1 SP0" }, { LS4_CB_DK_SP0, "DK SP0"    },
        { LS4_CB_SSA1_EMU, "SSA-1 Emu" }, { LS4_CB_DK_EMU, "DK Emu"    },
    };
    const uint8_t was = (uint8_t)ls4_proto_mode();
    unsigned k;

    puts("ald test -- Roland in Space's three reads, every mode that answers:");
    puts("  mode        idle      +4 us     +25 us     (us measured)");

    for (k = 0; k < sizeof m / sizeof m[0]; k++) {
        uint8_t  busy, taken, idle, at4, at25;
        uint32_t d4 = 0, d25 = 0;
        int ok;

        ls4_proto_write(m[k].cb);
        if (!ls4_proto_status_ald(&busy, &taken)) {
            printf("  %-10s does not answer the handshake\n", m[k].name);
            continue;
        }
        /*  Exactly what cpc_write_isr does, minus the FIFO work -- with
         *  interrupts off and the real offsets measured.
         *
         *  Both were needed. Without them this reported DK SP0 failing with
         *  3f where bf was wanted, because a USB completion interrupt from
         *  the previous line's printf landed between the write and the 4 us
         *  read and pushed it past the 12 us latch window. The firmware was
         *  right and the harness was not, which is the sort of thing a test
         *  should be able to tell you rather than leave you to guess.
         *
         *  And twice, the first pass thrown away. Unlike the write ISR, which
         *  runs from RAM and hands the CPC a byte worked out beforehand, this
         *  block calls busy_wait_us() and ls4_proto_status() in flash. The
         *  first `h` after a reflash (2026-11-05) fetched them through a cold
         *  cache, read "+4 us" at +11 and failed SSA-1 SP0; every run after
         *  that passed. The pass between the two lets the 12 us latch run
         *  out, and clearing pending leaves the chip idle again. */
        for (unsigned pass = 0; pass < 2; pass++) {
            idle = ls4_proto_status();
            { const uint32_t ints = save_and_disable_interrupts();
              const uint32_t t0 = time_us_32();
              sp0256_speak_note_ald_at(t0);
              busy_wait_us(4);
              d4   = time_us_32() - t0;
              at4  = ls4_proto_status();
              busy_wait_us(21);
              d25  = time_us_32() - t0;
              at25 = ls4_proto_status();
              restore_interrupts(ints); }
            sp0256_ald_pending = 0u;        /* leave nothing behind */
        }

        /* The DK modes carry SBY and /LRQ the other way round, so the byte a
           DK probe wants differs -- it tests bit 7 on its own, not &C0. */
        ok = (m[k].cb == LS4_CB_SSA1_SP0 || m[k].cb == LS4_CB_SSA1_EMU)
           ? ((idle & 0xC0u) == 0x80u && (at4 & 0xC0u) == 0x40u
                                     && (at25 & 0xC0u) == 0x00u)
           : (!(idle & 0x80u) && (at4 & 0x80u) && !(at25 & 0x80u));

        printf("  %-10s %02x        %02x (+%2u)  %02x (+%2u)  %s\n",
               m[k].name, idle, at4, (unsigned)d4, at25, (unsigned)d25,
               ok ? "ok" : "FAIL");
    }

    /*  And once more the way a game meets it: just after a disc load, with
     *  &FBFE's responder still on loan to the disc controller.
     *
     *  Every line above passed on 2026-11-05 while Roland in Space and World
     *  Pool, run from the drive in DK'tronics mode, found no synthesiser --
     *  the handshake was right and the responder was elsewhere. The probe
     *  reads &FBFE, writes 11 us later and reads again 1 us after that, so
     *  the loan has to be back inside the interrupt that saw the first read,
     *  with a status already loaded. This lends the responders as a disc
     *  access would, touches &FBFE as the watcher's interrupt does, and
     *  checks both, before the main loop has had a pass. */
    /*  Through the port the CURRENT mode reads. Since 3f7fddb (2026-11-17)
     *  only &FAEE in the SSA-1 modes and &FBFE in the DK'tronics modes take
     *  the loan back -- FutureOS reads &FBFE between disc commands, and
     *  handing the drive's responders away then broke it -- so touching
     *  &FBFE in an SSA-1 mode must NOT bring them back, and this test said
     *  FAIL for exactly the behaviour that was wanted. */
    const uint16_t probe = cpc_bus_speech_needs(LS4_ADDR_DK)     ? LS4_ADDR_DK
                         : cpc_bus_speech_needs(LS4_ADDR_MIRROR) ? LS4_ADDR_MIRROR : 0u;
    if (fdc_reads_on() && probe) {
        const uint sm = SM_READ0 + (probe == LS4_ADDR_DK ? LENT_DATA : LENT_MSR);
        const int was_lent = cpc_bus_fdc_lent();
        int lent_before, lent_after, loaded;
        fdc_isr_port_seen(FDC_MSR);          /* a disc access: claim ...    */
        fdc_tick();                          /* ... which the loop grants   */
        lent_before = cpc_bus_fdc_lent();
        { const uint32_t ints = save_and_disable_interrupts();
          fdc_isr_port_seen(probe);          /* the probe's first read      */
          lent_after = cpc_bus_fdc_lent();
          loaded     = (int)pio_sm_get_tx_fifo_level(pio, sm);
          restore_interrupts(ints); }
        printf("  %-10s on loan %s, back %s (via &%04X), %d status byte%s waiting  %s\n",
               "after load", lent_before ? "yes" : "NO", lent_after ? "NO" : "at once",
               (unsigned)probe, loaded, loaded == 1 ? "" : "s",
               (lent_before && !lent_after && loaded) ? "ok" : "FAIL");
        /*  And back as it was. The 664/6128 build holds the drive from boot,
         *  because FutureOS tests &FBF6 once at |OS (fdc_claim); left with
         *  the speech path, drive E would be gone until the card restarted. */
        if (was_lent && !cpc_bus_fdc_lent()) { fdc_claim(); fdc_tick(); }
    } else if (fdc_reads_on()) {
        puts("  after load  this mode reads neither &FAEE nor &FBFE -- skipped");
    } else {
        puts("  after load  GO is off, so nothing is lent -- skipped");
    }

    ls4_proto_write(was == LS4_MODE_SSA1_SP0 ? LS4_CB_SSA1_SP0 :
                    was == LS4_MODE_DK_SP0   ? LS4_CB_DK_SP0   :
                    was == LS4_MODE_SSA1_EMU ? LS4_CB_SSA1_EMU :
                    was == LS4_MODE_DK_EMU   ? LS4_CB_DK_EMU   : LS4_CB_SSA1_SP0);
    printf("  (mode restored to %u)\n", (unsigned)ls4_proto_mode());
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
