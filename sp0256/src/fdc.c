/*  The disc controller on the bus -- the write half.  GPL-3.  See fdc.h. */
#include <stdio.h>
#include <string.h>
#include "fdc.h"
#include "upd765.h"
#include "dsk.h"
#include "cpc_bus.h"
#include "ls4_hot.h"

/*  The execution trace lives with the ROM emulation on the card; the host
 *  harnesses that build this file have neither. */
__attribute__((weak)) void rom_trace_trigger(void) {}

/*  Likewise the drive light and the LED bar (cpc_bus.c, ls4_leds.c). */
#include "ls4_leds.h"
__attribute__((weak)) void cpc_bus_disc_act(bool write) { (void)write; }
__attribute__((weak)) void ls4_leds_disc(int on, uint8_t b) { (void)on; (void)b; }
#ifdef PICO_ON_DEVICE
#include "pico.h"
#include "hardware/sync.h"
#include "hardware/psram.h"
#include "hardware/xip_cache.h"
#include "hardware/timer.h"
#define FDC_IRQ_SAVE()      save_and_disable_interrupts()
#define FDC_IRQ_RESTORE(s)  restore_interrupts(s)
#define FDC_NOW_US()        time_us_32()
#else
#define FDC_IRQ_SAVE()      0u
#define FDC_IRQ_RESTORE(s)  ((void)(s))
#define FDC_NOW_US()        0u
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

/*  A write's bytes still waiting to be made permanent -- see image_writeback(). */
static uint8_t  img_dirty;
static uint32_t img_dirty_at, n_writebacks;

/*  For the flash disc library (firmware/flashdisc.c), which has to know two
 *  things it cannot see from outside: that the CPC has written to the disc
 *  in the drive, and that the disc in the drive has been replaced by
 *  somebody else -- an upload from the PC. Counters rather than flags, so
 *  that it can tell "since I last looked" without anyone clearing anything. */
static uint32_t write_gen, image_gen;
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
static uint32_t  n_abandoned[6];        /* writes that cut a phase short, by phase */
static uint32_t  n_runs;                /* runs handed to the DMA stream */
/*  Empty reads, put down to the phase the CPC was reading in -- the one
 *  whose bytes were queued, or the controller's own when none were. Taken
 *  once a pass, from the counts the bus layer drains, so approximate at a
 *  phase's edges and right in its middle. */
static uint32_t  st_msr_in[6], st_dat_in[6], st_last_m, st_last_d;
static volatile uint8_t reads_on;       /* answering FDC_MSR/FDC_DATA right now */

/*  GO, and the loan it makes on demand.
 *
 *  Answering the controller's reads takes two of the speech path's three
 *  read responders -- &FAEE and &FBFE -- because pio0 has no fifth state
 *  machine. Until 2026-11-04 GO took them for as long as it was on, and GO
 *  is on by default, so the DK'tronics status port and the Ultimate MIDI
 *  Card's "byte waiting" flag at &FBFE simply stopped answering.
 *
 *  Now the CPC's own accesses decide. Reading &FB7E or &FB7F claims the
 *  responders, from the main loop, so the first status read after a claim
 *  goes unanswered -- every disc routine seen so far polls the status until
 *  RQM, and reads it again. Touching &FBFE or &FAEE gives them back, once
 *  the controller is between commands, and that is done IN the interrupt
 *  (since 2026-11-05): a DK'tronics probe reads, writes and reads again
 *  inside 13 us, and a hand-back left to the main loop lost that race --
 *  see cpc_bus_fdc_return_now(). Only when the main loop is itself feeding
 *  the responders does the interrupt fall back to asking it to.
 *
 *  The motor port claims nothing any more. Switching the motor needs no read
 *  responder, and AMSDOS's motor-off a moment after a load -- which games
 *  run straight into their synthesiser probe -- took &FBFE away again just
 *  before the probe read it.
 *  Writes never needed the loan: they reach the controller through the
 *  queue whoever holds the responders. */
static uint8_t   go;
static void      answer(int on);
static volatile uint8_t claim_req, release_req;
static uint32_t  n_claims, n_releases, n_isr_releases;
/*  Set while fdc_tick() is feeding the lent responders: the interrupt must
    not repoint them under it, so it leaves the hand-back to the main loop. */
static volatile uint8_t tick_busy;

/*  The one byte staged for the data responder, and the status that belongs
 *  with it. Declared here rather than beside the functions that use them
 *  because fdc_reads() has to clear them and comes first. The long version of
 *  why they exist is above fdc_data_ready(). */
static uint8_t   staged_msr;            /* status for the oldest unread */
static volatile int staged_phase = -1;  /* the phase those bytes belong to */

/*  **Between a write and the controller taking it, RQM is clear.**
 *
 *  That is how a real uPD765 behaves -- it drops RQM the instant it accepts a
 *  byte and raises it again when it is ready for the next -- and it is the
 *  one thing this card could not do, because a write does not reach
 *  upd765_write() when the CPC makes it. The bus watcher's interrupt queues
 *  it and the main loop applies it, up to a pass or two later, and for that
 *  whole time the status still said what it said before the write.
 *
 *  After the LAST command byte of a READ DATA that is fatal. AMSDOS sends it
 *  and polls about 20 us later (&C6E5):
 *
 *      in a,(c) / jp p,wait     -- RQM set?
 *      and &20  / jr nz,data    -- EXM set: read a sector byte
 *      ret                      -- EXM clear: no execution phase
 *
 *  A real controller has RQM clear there. Ours still showed the command
 *  phase's 90 -- RQM set, EXM clear -- so AMSDOS took no sector bytes at all
 *  and handed the whole sector to its result reader (&C91C), which reads
 *  while CB is set and stores into a seven-byte buffer at &BE4C. 519 bytes
 *  later it had run through the stack and into screen memory at &C000. The
 *  dots on the screen were the sector; the crash was the RET into RAM. Every
 *  disc ROM, any directory, right after the first sector -- because READ
 *  DATA is the first command with an execution phase, and locating the
 *  sector is the slowest thing the controller does: flash code and the
 *  image's first PSRAM reads, all inside the window.
 *
 *  The watcher counts the writes it queues (wr_seen) and the controller
 *  counts the ones it takes (wr_done). While they differ, a byte is in
 *  flight and the published status has RQM clear -- see published_msr(). */
static volatile uint32_t wr_seen, wr_done;

/*  The drive light, and the drive's bytes on the LED bar.
 *
 *  D4 READ or D5 WRITE while a sector is in the execution phase (FORMAT
 *  counts as a write), held 100 ms past it so a single sector is a visible
 *  blink and a LOAD is a steady light. The bar shows whatever byte is passing
 *  at about 30 frames a second: they move every 18 us or so, far too fast to
 *  read, so showing every one would only be a uniform glow -- this is data
 *  going past instead. */
static uint8_t  light_byte, light_on;
static uint32_t light_at, light_hold;

static void disc_light(void)
{
    const int rd = the_fdc.phase == UPD_EXEC_READ;
    const int wr = the_fdc.phase == UPD_EXEC_WRITE
                || the_fdc.phase == UPD_EXEC_FORMAT;
    const uint32_t now = FDC_NOW_US();
    if (rd || wr) {
        if (!light_on || (uint32_t)(now - light_at) >= 33000u) {
            light_at = now;
            light_on = 1;
            cpc_bus_disc_act(wr != 0);
            ls4_leds_disc(1, light_byte);
        }
        light_hold = now;
    } else if (light_on && (uint32_t)(now - light_hold) >= 100000u) {
        light_on = 0;
        ls4_leds_disc(0, 0);
    }
}

/*  **How many bytes are queued and not yet taken is the FIFO's LEVEL, and
 *  nothing else.**
 *
 *  There used to be a `staged` counter here, incremented when a byte was
 *  handed over and decremented by comparing the responder's completed-read
 *  count against the last value seen. That count is the wrong thing to
 *  reconcile against, for two reasons that only show up on hardware:
 *
 *    * it LAGS -- it advances when the main loop drains the responder's RX
 *      FIFO, not when the CPC reads, so within one pass the CPC can take
 *      several bytes that `staged` does not know about; and
 *    * it DROPS -- that RX FIFO is four deep and the PIO program uses
 *      `push noblock`, so a CPC reading faster than the loop drains loses
 *      events outright, and a lost event is a byte `staged` is never told
 *      about.
 *
 *  Either one leaves `staged` permanently above the truth, and then the
 *  phase guard in fdc_data_ready() latches: `staged` is non-zero, its phase
 *  is the OLD one, so nothing new is ever staged -- while published_msr()
 *  gates RQM off because the FIFO is empty. The CPC polls a status that says
 *  "I will send, but not yet" for ever, and the result phase never happens.
 *
 *  That is the `50 x58574` in the card's own status log: 0.84 seconds of
 *  CB set, DIO set, RQM clear, after a sector whose 512 bytes were all
 *  correct, with AMSDOS and Parados dying identically at the same place.
 *
 *  The level cannot lag and cannot drop: the hardware decrements it as the
 *  CPC takes each byte. So ask it. */

/*  The last command that reached a result phase, with its parameters and the
 *  bytes it answered with.
 *
 *  Every abnormal termination in upd765.c returns SEVEN bytes -- ST0 ST1 ST2
 *  C H R N -- and so does a successful single-sector read, whose End of
 *  Cylinder status is an abnormal termination by definition. So a count of
 *  result bytes cannot tell a working transfer from a refused one, but ST0's
 *  top bits and ST1 say exactly which it was. Guessing from the counts went
 *  round in circles; this does not. */
static uint8_t   last_cmd[9], last_ncmd, last_res[7], last_nres, last_pcn;
static int       prev_phase = -1;

/*  Every DISTINCT status value we have published, in order, with how many
 *  passes each one lasted.
 *
 *  Three guesses about why Parados stops after SENSE INT have now been wrong,
 *  and the reason is that "PUBLISHED 80" is only the value at the moment the
 *  report runs. What the CPC acts on is the SEQUENCE. A machine waiting for
 *  a status that went past in one pass, or that never appeared at all, looks
 *  identical in a snapshot. */
#define MSRLOG_N 24
static uint8_t   msrlog[MSRLOG_N];
static uint32_t  msrlog_passes[MSRLOG_N];
static uint8_t   msrlog_n;
static int       msrlog_last = -1;

static void msrlog_put(uint8_t v)
{
    if (msrlog_last == (int)v) {
        if (msrlog_n) msrlog_passes[msrlog_n - 1]++;
        return;
    }
    msrlog_last = (int)v;
    if (msrlog_n < MSRLOG_N) {
        msrlog[msrlog_n] = v;
        msrlog_passes[msrlog_n] = 1;
        msrlog_n++;
    }
}
static uint8_t   published_msr(void);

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
    n_served = n_runs = 0;
    memset(n_abandoned, 0, sizeof n_abandoned);
    memset(st_msr_in, 0, sizeof st_msr_in);
    memset(st_dat_in, 0, sizeof st_dat_in);
    st_last_m = st_last_d = 0;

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

void fdc_image_attach_for_test(dsk_t *disc)
{
    upd765_reset(&the_fdc, disc, 1);
    img_live = (uint8_t)(disc ? 1 : 0);
    staged_phase = -1;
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
    image_gen++;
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

uint32_t fdc_write_gen(void) { return write_gen; }
int      fdc_motor_on(void)  { return the_fdc.motor != 0; }
uint32_t fdc_image_gen(void) { return image_gen; }
uint32_t fdc_image_len(void) { return img_live ? store.hdr.len : 0u; }
const uint8_t *fdc_image_data(void) { return store.data; }

/*  Between commands, and nothing of the last write still waiting to reach the
 *  chip: the moment a snapshot of the disc means anything. */
int fdc_image_busy(void)
{
    return the_fdc.phase != UPD_IDLE || img_dirty;
}

/*  Take the disc out of the drive, leaving its bytes where they are. A swap
 *  still has to write them back to flash, and while it does the CPC must see
 *  an empty drive -- not the old disc, which it could go on writing to. */
void fdc_image_eject(void)
{
    img_live = 0;
    upd765_reset(&the_fdc, NULL, 0);
}

void fdc_bus_reset(void)
{
    if (!enabled) return;
    n_reset++;
    /*  **The disc stays in the drive.** &F8FF resets the CONTROLLER; it does
     *  not eject a floppy, and a real machine does not lose its disk because
     *  something wrote the peripheral reset port.
     *
     *  Passing NULL here is what made the first working CAT say "disc
     *  missing" with an image sitting in PSRAM. Parados writes &F8FF once
     *  during its boot, so the drive was emptied before it ever asked --
     *  and then READ ID answered IC|NR, Not Ready, exactly as
     *  docs/disc-emulation.md says an empty drive should. Every byte was
     *  right; the question was wrong.  */
    upd765_reset(&the_fdc, img_live ? &the_disc : NULL, img_live ? 1 : 0);
    staged_phase = -1;
    /*  **And whatever was staged for the old command goes with it.** A CPC
     *  that crashed half way through a result left four of its bytes in the
     *  data responder's FIFO, and the status still said D0 -- "result
     *  waiting" -- over a controller that had been reset to idle. The next
     *  disc ROM to boot read four stale bytes as an answer to nothing.
     *  Lending again clears both FIFOs and republishes from the controller
     *  as it now is. Measured 2026-11-04, after CP/M crashed mid-result. */
    if (reads_on) {
        /*  ...without letting go. Handing the responders back and lending
         *  them again left &FB7E/&FBF6 unanswered, then reading &10, for as
         *  long as that took -- and FutureOS's |OS writes &F8FF (ROM A
         *  &F5D7) shortly before it tests each controller ONCE for &80 (ROM
         *  C &F95A, &F965). The main loop gets to the &F8FF only after the
         *  speech bytes |OS sent first, so the test could land in the gap:
         *  no Vortex drive E, 2026-11-17. Clearing both FIFOs in place and
         *  republishing does what the re-lend was for, with no gap. */
        wr_done = wr_seen;
        cpc_bus_fdc_clear_fifos();
        cpc_bus_fdc_fill_data();
        cpc_bus_fdc_msr(published_msr());
    }
}

void fdc_bus_read_seen(uint16_t addr)
{
    if (!enabled || addr != FDC_DATA) return;
    n_read++;

    /*  **ONLY WHEN SOMEBODY ELSE ANSWERED.** These two paths are mutually
     *  exclusive and the hardware made that plain. This one exists because a
     *  real controller was serving the disk and our copy had to follow along;
     *  it advances the phase on a read it did not answer. Once we answer them
     *  ourselves, fdc_next_byte() does the advancing, and doing it here as
     *  well advances TWICE per read.
     *
     *  The second CAT said exactly that: one byte queued, four reads of the
     *  data register, three of them starved, and the controller at UPD_IDLE.
     *  SENSE INT returns two result bytes -- we staged the first, the CPC
     *  took it, and the watcher then retired the second into nowhere, which
     *  left the controller finished while Parados was still waiting for it.
     *
     *  The count is still kept, because "the CPC read our data register this
     *  many times" is worth knowing either way. */
    if (reads_on) return;

    /*  The byte is discarded: somebody else answered this read and we cannot
     *  see what they said. Calling through upd765_read() is the point --
     *  it advances the phase, steps the sector pointer and retires a result
     *  byte exactly as it would if we had served it. */
    (void)upd765_read(&the_fdc);
}

/*  **A new opcode in front of an unread answer.** The controller stages a
 *  result ahead and goes idle once the last byte is queued (fdc_next_byte()),
 *  so it takes the next write for a new command while the old answer's tail
 *  still sits in the data responder's FIFO -- and that tail would then be
 *  read as the start of the new answer. No disc ROM writes then: the status
 *  says D0 while bytes are queued, and Parados and AMSDOS give a write up when
 *  DIO is set. FutureOS waits for RQM alone, and after a read that came a
 *  few microseconds too early it is one byte behind and does exactly this
 *  (upd765_result_abandoned() has the whole story).
 *
 *  So the tail goes, and a SENSE INT's interrupt stays pending. Interrupts
 *  held off across it: the bus watcher's publish must not see the FIFO
 *  half-emptied. wr_done has not counted this write yet, so the status it
 *  publishes is "busy" until the new command has been taken. */
static void result_abandoned(void)
{
    const uint32_t s = FDC_IRQ_SAVE();
    n_abandoned[the_fdc.phase]++;
    cpc_bus_fdc_drop_data();
    staged_phase = -1;
    upd765_abandon(&the_fdc);
    cpc_bus_fdc_msr(published_msr());
    FDC_IRQ_RESTORE(s);
}

/*  Whether a write now cuts something short. Idle with bytes still queued:
 *  the answer's tail. In the middle of a sector, or in a result phase whose
 *  bytes are not even queued yet: the CPU cannot have read them, so it has
 *  given them up -- FutureOS does after an empty status read (upd765.c). A
 *  disc ROM that follows the protocol writes in none of these: the status
 *  says DIO set throughout. */
static int cuts_short(void)
{
    switch (the_fdc.phase) {
        case UPD_EXEC_READ:
        case UPD_RESULT:  return 1;
        case UPD_IDLE:    return cpc_bus_fdc_data_level() != 0;
        default:          return 0;
    }
}

int fdc_bus_write(uint16_t addr, uint8_t data)
{
    /*  Before wr_done counts it, so the status stays "busy" meanwhile. */
    if (addr == FDC_DATA && enabled && reads_on && cuts_short())
        result_abandoned();

    /*  Counted before anything can return: wr_seen counts every write the
     *  watcher queued, so this must count every one it is handed. */
    if (addr == FDC_DATA) wr_done++;
    if (!enabled) return 0;             /* let the address fall through */

    /*  Not a switch: FDC_DATA is the port pair's variable now, see fdc.h. */
    if (addr == FDC_DATA) {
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
            if (the_fdc.phase == UPD_EXEC_WRITE) light_byte = data;
            upd765_write(&the_fdc, data);
            n_data++;
            return 1;
    }
    if (addr == FDC_MOTOR) {
            upd765_motor(&the_fdc, data);
            n_motor++;
            return 1;
    }
    return 0;
}

/*  ---- answering reads ---------------------------------------------- */

/*  Take the two responders, or give them back. */
static void answer(int on)
{
    const uint8_t want = (uint8_t)(on ? 1 : 0);
    if (want == reads_on) return;
    reads_on = want;
    wr_done = wr_seen;                  /* nothing is in flight across this */
    staged_phase = -1;
    cpc_bus_fdc_lend(want);
    if (want) { cpc_bus_fdc_fill_data(); cpc_bus_fdc_msr(published_msr()); }
}

/*  The port pair. Amstrad unless the setting kept in flash says Vortex --
 *  and in the 664/6128 build, Vortex from the first instruction, so there is
 *  no moment at which this card could answer the machine's own &FB7E. */
#ifdef LS4_CPC_664_6128
volatile uint16_t LS4_HOT_DATA fdc_msr_port = FDC_MSR_VORTEX;
#else
volatile uint16_t LS4_HOT_DATA fdc_msr_port = FDC_MSR_AMSTRAD;
#endif

void fdc_set_vortex(int on)
{
#ifdef LS4_CPC_664_6128
    /*  The machine's own controller is at &FB7E: never there. */
    on = 1;
#endif
    const uint16_t want = on ? FDC_MSR_VORTEX : FDC_MSR_AMSTRAD;
    if (want == fdc_msr_port) return;
    /*  Give the responders back before the address moves, so neither is left
     *  answering the old pair; the CPC's next access to the new pair claims
     *  them again, as it would after any hand-back. */
    tick_busy = 1;
    answer(0);
    claim_req = release_req = 0;
    fdc_msr_port = want;
    tick_busy = 0;
}

int fdc_vortex(void) { return fdc_msr_port == FDC_MSR_VORTEX; }

void fdc_reads(int on)
{
#ifdef LS4_CPC_664_6128
    /*  A 664 or 6128 has its own uPD765 on &FB7E/&FB7F. Every way of turning
     *  reads on comes through here -- the console's GO, the setting kept in
     *  flash, the library's fallback when it cannot start -- so this is the
     *  one place to refuse them all AT THAT PAIR. The Vortex pair, &FBF6/&FBF7,
     *  is nobody's on these machines but a Vortex F1-S/D's, and fdc_msr_port
     *  cannot be anything else in this build; the check is kept anyway, so a
     *  future change to the port logic fails safe. Writes are still watched. */
    if (fdc_msr_port != FDC_MSR_VORTEX) on = 0;
#endif
    tick_busy = 1;
    go = (uint8_t)(on ? 1 : 0);
    claim_req = release_req = 0;
    if (!go) answer(0);
    tick_busy = 0;
}

/*  Take the responders now, without waiting for the CPC's first access to
 *  the drive. The loan is normally claimed on demand -- the first access
 *  claims it and the main loop answers from the next one -- which leaves
 *  that first read unanswered. FutureOS tests each controller ONCE at |OS
 *  (ROM C &F965 for the Vortex pair), and on a 664/6128 nothing touches the
 *  card's drive before that, so the test read the floating bus and FutureOS
 *  had no drive E. Claimed at boot, it answers from the first read; a DK or
 *  SSA-1 program still takes the ports back as before (fdc_isr_port_seen). */
void fdc_claim(void)
{
    if (go && !reads_on) claim_req = 1;
}

int fdc_reads_on(void) { return go; }
int fdc_answering(void) { return reads_on; }

/*  The bus layer's (cpc_bus.c); the host harness has none. */
__attribute__((weak)) int  cpc_bus_speech_needs(uint16_t addr) { (void)addr; return 1; }
__attribute__((weak)) void cpc_bus_fdc_clear_fifos(void) { }
__attribute__((weak)) void cpc_bus_fdc_drop_data(void) { }
__attribute__((weak)) int  cpc_bus_fdc_stream(const uint8_t *s, unsigned n) { (void)s; (void)n; return 0; }
__attribute__((weak)) int  cpc_bus_fdc_streaming(void) { return 0; }

/*  From the bus watcher's interrupt, for an access to one of the five ports
 *  the loan is about. A flag and nothing else: see `go`.
 *
 *  &FBFE and &FAEE take the responders back only in a speech mode that
 *  answers them: &FAEE in the SSA-1 modes, &FBFE in the DK'tronics ones
 *  (cpc_bus_speech_needs). In DECtalk, Epson and the rest nothing there is
 *  needed -- the speech path talks through &FBEE, which is never lent --
 *  and a read of them is a probe or a background ROM's poll: FutureOS's
 *  DK'tronics probe, DKSPEECH.ROM fifty times a second. Taking the drive
 *  away for those made the next status read find nobody there. */
void LS4_HOT(fdc_isr_port_seen)(uint16_t addr)
{
    if (!go) return;
    if (addr == FDC_MSR || addr == FDC_DATA) {
        if (!reads_on) claim_req = 1;
    } else if (addr != FDC_MOTOR && reads_on && cpc_bus_speech_needs(addr)) {
        /*  &FBFE / &FAEE: the speech path's. Give them back now if nothing
            is in flight; otherwise the main loop does it between commands. */
        if (!tick_busy && the_fdc.phase == UPD_IDLE && wr_done == wr_seen) {
            reads_on = 0;
            staged_phase = -1;
            release_req = 0;
            cpc_bus_fdc_return_now();
            n_releases++; n_isr_releases++;
        } else {
            release_req = 1;
        }
    }
}

/*  Stage bytes ahead, and publish the status that belongs with the oldest
 *  one still unread. Two faults, in order, got this here.
 *
 *  **Filling the FIFO naively hung the CPC.** The Main Status Register and
 *  the data stream come out of the same state: queueing a byte means calling
 *  upd765_read(), which advances the phase. Staging SENSE INT's two result
 *  bytes took the controller to UPD_IDLE, so the status said 80, "ready for a
 *  command", while the two bytes sat unread. Parados waited for DIO to say "I
 *  have something for you" and the status had already claimed the command was
 *  over -- 1,467,412 status polls and ZERO reads of the data register.
 *
 *  **Then staging exactly ONE byte starved.** The justification was a
 *  measured ratio -- a CPC polls the status about thirty times per data byte,
 *  63,851 against 2,085 in a CAT -- so one pass of the main loop per byte
 *  looked like thirty chances where one was needed. That ratio is for SECTOR
 *  DATA. Result bytes are read in a tight seven-byte loop, and after each one
 *  a whole pass is needed to notice the read and stage the next. READ ID
 *  answered correctly (00 00 00 00 00 c1 02, a normal termination) and four
 *  of thirteen reads were still starved, so Parados read &7F in the middle of
 *  the seven and never issued READ DATA at all.
 *
 *  **What makes staging ahead safe is that the MSR is constant within a
 *  phase**: D0 for every result byte, F0 for all 512 bytes of a sector. It
 *  changes only when the phase does. So capture the status once, when the
 *  first byte is staged, and publish it until every staged byte has been
 *  taken -- then the CPC is always told the status that goes with the byte it
 *  is about to read, however far ahead the controller has run. Four deep is
 *  the FIFO's depth and about 40 us of slack.
 *
 *  The trade is that the controller advances before the CPC has taken the
 *  bytes, so an abandoned transfer loses them. n_served is reported for
 *  exactly that reason.  */
/*  The controller has a byte to give only in a phase where it is talking.
 *  UPD_IDLE and UPD_CMD are the controller LISTENING -- it is collecting an
 *  opcode or its parameters, and the Main Status Register says so with RQM
 *  set and DIO clear. Handing a byte over then would be answering a question
 *  nobody asked, and worse, upd765_read() in those phases has nothing
 *  meaningful to return. */
int fdc_data_ready(void)
{
    /*  **Never stage across a phase change.**
     *
     *  One status is published for everything in the FIFO, so everything in
     *  the FIFO has to belong to one phase. Without this, the 512th byte of a
     *  sector and the first of the seven result bytes were staged together,
     *  and the whole result phase went out under the EXECUTION phase's
     *  status -- the log read `f0 x1214  80 x39151` with no d0 anywhere, and
     *  `staged msr f0`. EXM set says "still handing over sector data" about
     *  bytes that exist because the sector finished.
     *
     *  Parados survived it, because its result reader only tests CB. A driver
     *  that tested EXM would have taken seven result bytes as sector data.
     *
     *  Stopping here lets the FIFO drain first; the next pass stages the new
     *  phase's bytes and captures the status that belongs with them. */
    if (cpc_bus_fdc_data_level() && staged_phase != (int)the_fdc.phase)
        return 0;

    switch (the_fdc.phase) {
        case UPD_EXEC_READ:
        case UPD_RESULT:   return 1;
        default:           return 0;
    }
}

int fdc_stream_next(void)
{
    const uint8_t *p;
    unsigned n;
    /*  The phase rule of fdc_data_ready(): one status for all that is
     *  queued, so a new phase waits for the old one's bytes to go. */
    if (cpc_bus_fdc_data_level() && staged_phase != (int)the_fdc.phase) return 0;
    n = upd765_peek(&the_fdc, &p);
    if (!n) return 0;
    if (n > 512u) n = 512u;            /* the stream's buffer: bigger sectors go in runs */
    {   /*  The status for the oldest unread byte, before the run moves the
         *  phase on -- as fdc_next_byte() does for one. */
        const uint8_t m  = upd765_msr(&the_fdc);
        const int     ph = (int)the_fdc.phase;
        const int     sector = ph == UPD_EXEC_READ;
        if (!cpc_bus_fdc_data_level()) { staged_msr = m; staged_phase = ph; }
        if (!cpc_bus_fdc_stream(p, n)) return 0;
        if (sector) light_byte = p[n - 1u];
        upd765_consume(&the_fdc, n);
        n_served += n;
        n_runs++;
    }
    return 1;
}

uint8_t fdc_next_byte(void)
{
    /*  Capture the status for the OLDEST unread byte only. Before the read,
     *  because the read is what advances the phase. */
    if (!cpc_bus_fdc_data_level()) {
        staged_msr   = upd765_msr(&the_fdc);
        staged_phase = (int)the_fdc.phase;
    }
    n_served++;
    {
        const int sector = the_fdc.phase == UPD_EXEC_READ;
        const uint8_t b  = upd765_read(&the_fdc);
        if (sector) light_byte = b;         /* for the LED bar */
        return b;
    }
}

/*  What the status responder should be handing out: the status that belongs
 *  with the oldest byte still waiting, the controller's own otherwise. */
static uint8_t LS4_HOT(published_msr)(void)
{
    /*  The FIFO's LEVEL decides, not the staged count.
     *
     *  Those differ for one pass after the CPC drains the FIFO, before the
     *  release is noticed -- and in that pass the staged status was published
     *  with RQM gated off, which put a `50` in the log between the last
     *  result byte and the idle `80`. The real part goes straight from D0 to
     *  80 there; 50 says "busy, will send, not ready" about a command that
     *  has finished. One pass of a state the hardware never shows.
     *
     *  Asking the FIFO instead is both simpler and truthful: if a byte is
     *  really waiting, publish the status that belongs with it; if not, the
     *  controller's own status is the honest answer.  */
    /*  A written byte has not reached the controller yet: it is busy, and
     *  whatever it said before that byte no longer holds. */
    if (wr_seen != wr_done)
        return (uint8_t)((upd765_msr(&the_fdc) & ~MSR_RQM) | MSR_CB);

    const unsigned level = cpc_bus_fdc_data_level();
    uint8_t msr = level ? staged_msr : upd765_msr(&the_fdc);

    /*  **RQM is the FIFO's to claim, not the controller's.**
     *
     *  The bit means "a byte is in the data register, come and get it". While
     *  the controller is GIVING (DIO set), the byte is in the responder's
     *  FIFO -- so if that is empty, RQM must be clear however far ahead the
     *  controller has run.
     *
     *  Leaving it set is what survived two attempts at this. With one byte
     *  staged, and then with four, the window between the CPC draining the
     *  FIFO and the next pass noticing still advertised a byte that was not
     *  there: Parados read 11 times for 9 bytes, got &7F twice inside READ
     *  ID's CHRN, and concluded the disk had IBM sector numbering.
     *
     *  Clearing it is also the right failure: a CPC that polls and sees "not
     *  ready" simply polls again, which is exactly what it does between bytes
     *  on real hardware.
     *
     *  Only on the giving side. An idle controller reports 80 -- RQM set, DIO
     *  clear -- meaning "ready to accept a command", and that has nothing to
     *  do with this FIFO. */
    if ((msr & MSR_DIO) && level == 0)
        msr = (uint8_t)(msr & ~MSR_RQM);

    return msr;
}

uint8_t fdc_published_msr_for_test(void) { return published_msr(); }

/*  In SRAM, like everything the bus watcher's interrupt calls. It was in
 *  flash, and measured up to 4 us -- on EVERY read of the data register,
 *  queued ahead of whatever came next, ROM selects included. */
/*  From the bus watcher's interrupt, for every write to the data register it
 *  has queued: the CPC must see RQM drop NOW, not when the main loop gets to
 *  the byte. See wr_seen. */
void LS4_HOT(fdc_isr_after_data_write)(void)
{
    wr_seen++;
    if (!reads_on) return;
    cpc_bus_fdc_msr(published_msr());
}

void LS4_HOT(fdc_isr_after_data_read)(void)
{
    if (!reads_on) return;
    /*  THE MINIMUM, and deliberately not what fdc_tick() does.
     *
     *  Only two things: notice the byte has gone, and republish the status.
     *  Staging the NEXT byte is left to the main loop, because that means
     *  upd765_read() -- a call into flash, up to four times -- and this runs
     *  in the bus watcher's interrupt, where the speech path's own prime
     *  budget is 4 us and it currently spends 1.
     *
     *  Leaving the staging out costs nothing that matters: with the FIFO
     *  empty mid-stream, published_msr() falls back to the controller's own
     *  status with RQM gated off, so the CPC waits -- which is correct -- and
     *  the loop stages the next byte within a pass. What could NOT wait for a
     *  pass is the status, and that is all this does.
     *
     *  There is no bookkeeping left to do here. It used to reconcile the
     *  `staged` counter against the responder's completed-read count, which
     *  was both the deadlock described at the top of this file and a race:
     *  this runs in the bus watcher's interrupt and fdc_tick() runs in the
     *  main loop, and both were writing that counter. The FIFO level needs
     *  neither. */
    cpc_bus_fdc_msr(published_msr());
}

/*  **A SAVE has to outlive a reboot**, and on its own it did not.
 *
 *  A sector write goes straight into the PSRAM image, which is right -- but
 *  two things were left behind that only the upload path took care of. The
 *  header's sum, checked at boot, still described the image as uploaded, so
 *  the next boot called the disc corrupt and came up with the drive empty.
 *  And PSRAM sits behind the write-back XIP cache, so the new sector could
 *  still be in a dirty cache line, not in the chip, when the card rebooted --
 *  see fdc_image_commit() for the measurement that proved that one.
 *
 *  So a write command marks the image dirty, and once the controller has
 *  been idle for a quarter of a second the sum is brought up to date and the
 *  cache is cleaned, exactly as an upload ends. A SAVE writes several
 *  sectors and then the directory; waiting for quiet does that once rather
 *  than once a sector. The sum is a few milliseconds of main loop over
 *  190 KB, which the CPC cannot notice between commands: its next command
 *  byte is acknowledged from the bus interrupt either way. */


static void image_writeback(void)
{
    if (!img_dirty || the_fdc.phase != UPD_IDLE) return;
    if ((uint32_t)(FDC_NOW_US() - img_dirty_at) < 250000u) return;
    img_dirty = 0;
    if (store.hdr.magic != DSK_MAGIC || !store.hdr.len) return;   /* not ours */
    store.hdr.sum = sum32(store.data, store.hdr.len);
    xip_cache_clean_all();
    n_writebacks++;
}

void fdc_tick(void)
{
    /*  The loan. Claimed at once; given back only between commands, and
     *  only once every queued write has reached the controller, so nothing
     *  the CPC sent is mid-flight across the switch. */
    if (go) {
        tick_busy = 1;
        if (claim_req) {
            claim_req = 0;
            if (!reads_on) { answer(1); n_claims++; }
        }
        if (release_req && reads_on && the_fdc.phase == UPD_IDLE && wr_done == wr_seen) {
            release_req = 0;
            answer(0); n_releases++;
        }
        tick_busy = 0;
    }
    /*  The light, the write-back and the phase bookkeeping run whenever the
     *  card is the drive, loan or no loan: the responders can go back to the
     *  speech path a moment after a SAVE, and the disc must still be kept. */
    if (!go) return;
    disc_light();
    image_writeback();

    /*  A command has just answered: keep what it said. */
    if ((int)the_fdc.phase != prev_phase) {
        if (prev_phase == UPD_EXEC_WRITE || prev_phase == UPD_EXEC_FORMAT) {
            img_dirty    = 1;
            img_dirty_at = FDC_NOW_US();
            write_gen++;
        }
        /*  The end of a READ DATA's result phase is the execution trace's
         *  trigger: every disc ROM so far has died within moments of it. */
        if (prev_phase == UPD_RESULT && the_fdc.phase == UPD_IDLE
            && (last_cmd[0] & 0x1Fu) == 0x06u)
            rom_trace_trigger();
        if (the_fdc.phase == UPD_RESULT) {
            unsigned i;
            last_ncmd = the_fdc.ncmd; last_nres = the_fdc.nres;
            last_pcn  = the_fdc.pcn;
            for (i = 0; i < sizeof last_cmd && i < the_fdc.ncmd; i++)
                last_cmd[i] = the_fdc.cmd[i];
            for (i = 0; i < sizeof last_res && i < the_fdc.nres; i++)
                last_res[i] = the_fdc.res[i];
        }
        prev_phase = (int)the_fdc.phase;
    }

    if (!reads_on) return;

    /*  Order matters. The status is what a CPC polls before it reads, so the
     *  byte must be in place before the status announces it. */
    tick_busy = 1;
    cpc_bus_fdc_fill_data();
    {
        uint32_t ms, ds;
        const int ph = cpc_bus_fdc_data_level() && staged_phase >= 0
                     ? staged_phase : (int)the_fdc.phase;
        cpc_bus_fdc_counts(NULL, &ms, NULL, &ds);
        if (ms != st_last_m) { st_msr_in[ph] += ms - st_last_m; st_last_m = ms; }
        if (ds != st_last_d) { st_dat_in[ph] += ds - st_last_d; st_last_d = ds; }
    }
    {
        /*  Computed and published as one step. Otherwise a write can land
         *  between the two, the hook publishes "busy", and this then puts
         *  back the status it worked out before the write -- the stale one
         *  the hook exists to remove. Both calls are in SRAM; this holds
         *  interrupts off for about a microsecond. */
        const uint32_t irq = FDC_IRQ_SAVE();
        const uint8_t m = published_msr();
        cpc_bus_fdc_msr(m);
        FDC_IRQ_RESTORE(irq);
        msrlog_put(m);
    }
    tick_busy = 0;
}

void fdc_report(void)
{
    static const char *const phase[] = {
        "IDLE", "CMD", "EXEC READ", "EXEC WRITE", "EXEC FORMAT", "RESULT"
    };

    const unsigned pm = FDC_MSR, pd = FDC_DATA;
    printf("-- fdc --\n");
    printf("emulation          : %s\n", enabled ? "on" : "off");
    printf("ports              : &%04X/&%04X  (%s; 'VX' switches)\n", pm, pd,
           fdc_vortex() ? "Vortex F1-S/D, VDOS" : "Amstrad, AMSDOS/Parados/VDOS 2.0");
    printf("GO                 : %s   claimed %u times, given back %u (%u of them at once, in the interrupt)\n",
           go ? "on" : "off", (unsigned)n_claims, (unsigned)n_releases,
           (unsigned)n_isr_releases);
    printf("answering reads    : %s%s\n", reads_on ? "YES" : "no",
           reads_on ? "  (&FAEE and &FBFE on loan until the CPC next uses them)"
                    : go ? "  (the speech path has them until the CPC next uses the drive)"
                         : "  (GO off: a real interface owns these ports)");
    if (reads_on) {
        uint32_t mr, ms, dr, ds;
        cpc_bus_fdc_counts(&mr, &ms, &dr, &ds);
        printf("bytes we queued    : %u\n", (unsigned)n_served);
        printf("runs by DMA        : %u   (sectors and answers streamed whole)\n",
               (unsigned)n_runs);
        printf("cut short by writes: idle %u, mid-sector %u, mid-answer %u%s\n",
               (unsigned)n_abandoned[UPD_IDLE], (unsigned)n_abandoned[UPD_EXEC_READ],
               (unsigned)n_abandoned[UPD_RESULT],
               (n_abandoned[UPD_IDLE] | n_abandoned[UPD_EXEC_READ] | n_abandoned[UPD_RESULT])
                   ? "   <-- the CPU wrote with bytes unread (FutureOS after an "
                     "empty read); dropped" : "");
        printf("&%04X reads served : %u   starved: %u%s\n", pm,
               (unsigned)mr, (unsigned)ms,
               ms ? "   <-- served from an empty FIFO: 'not ready', polled again" : "");
        printf("&%04X reads served : %u   starved: %u%s\n", pd,
               (unsigned)dr, (unsigned)ds,
               ds ? "   <-- the CPC read junk instead of data" : "");
        printf("starved, by phase  : status idle %u cmd %u sector %u result %u"
               " | data idle %u cmd %u sector %u result %u\n",
               (unsigned)st_msr_in[UPD_IDLE], (unsigned)st_msr_in[UPD_CMD],
               (unsigned)st_msr_in[UPD_EXEC_READ], (unsigned)st_msr_in[UPD_RESULT],
               (unsigned)st_dat_in[UPD_IDLE], (unsigned)st_dat_in[UPD_CMD],
               (unsigned)st_dat_in[UPD_EXEC_READ], (unsigned)st_dat_in[UPD_RESULT]);
    }
    printf("writes to &%04X    : %u   of which commands: %u\n", pd,
           (unsigned)n_data, (unsigned)n_cmd);
    printf("reads of &%04X seen: %u   (answered by whoever else is on the "
           "bus; we follow the state)\n", pd, (unsigned)n_read);
    printf("writes to &FA7E    : %u   motor now: %s\n",
           (unsigned)n_motor, the_fdc.motor ? "on" : "off");
    printf("peripheral resets  : %u\n", (unsigned)n_reset);
    /*  BOTH, because they can differ and only one of them is what the CPC
     *  sees. The controller's own MSR is what upd765.c thinks; the published
     *  one is what the status responder is handing out, after the staging
     *  substitution and the RQM gate. A hang where these disagree is a
     *  different fault from one where they do not. */
    printf("phase              : %s   controller msr %02x, PUBLISHED %02x\n",
           phase[the_fdc.phase], upd765_msr(&the_fdc), published_msr());
    printf("queued in fifo     : %u   its phase %d   staged msr %02x\n",
           cpc_bus_fdc_data_level(), staged_phase, (unsigned)staged_msr);
    printf("disc in the drive  : %s\n", fdc_image_status());
    printf("written back       : %u time%s since boot%s\n", (unsigned)n_writebacks,
           n_writebacks == 1 ? "" : "s",
           img_dirty ? "   (a write is waiting to be written back)" : "");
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

    if (last_nres) {
        unsigned i;
        printf("last result        : cmd");
        for (i = 0; i < last_ncmd; i++) printf(" %02x", last_cmd[i]);
        printf("  ->");
        for (i = 0; i < last_nres; i++) printf(" %02x", last_res[i]);
        printf("   (pcn %u)\n", (unsigned)last_pcn);
        /*  Name it, because ST0 and ST1 are the whole answer and nobody
         *  remembers the bits. */
        if (last_nres == 7) {
            const uint8_t st0 = last_res[0], st1 = last_res[1], st2 = last_res[2];
            printf("                   : %s%s%s%s%s\n",
                   (st0 & 0x08u) ? "NOT READY " : "",
                   (st1 & 0x04u) ? "No Data (id not on the track) " : "",
                   (st1 & 0x01u) ? "Missing Address Mark " : "",
                   (st1 & 0x80u) ? "End of Cylinder -- a NORMAL single-sector read " : "",
                   (st2 & 0x10u) ? "Wrong Cylinder " : "");
        }
    }
    if (msrlog_n) {
        unsigned i;
        printf("status we published, in order (value x passes):\n ");
        for (i = 0; i < msrlog_n; i++) {
            printf(" %02x x%u", msrlog[i], (unsigned)msrlog_passes[i]);
            if ((i + 1) % 6 == 0 && i + 1 < msrlog_n) printf("\n ");
        }
        puts(msrlog_n == MSRLOG_N ? "   (log full)" : "");
    }
    printf("commands, oldest first (%u):\n ", (unsigned)seen_n);
    for (unsigned i = 0; i < seen_n; i++) {
        const unsigned k = (seen_at + SEEN_N - seen_n + i) % SEEN_N;
        printf(" %02x %-12s", seen[k], cmd_name(seen[k]));
        if ((i + 1) % 4 == 0 && i + 1 < seen_n) printf("\n ");
    }
    puts("");
}
