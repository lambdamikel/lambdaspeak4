/*  The card's disc path, on the host, driven by a model of Parados.  GPL-3.
 *
 *  Every fault in the read path's bring-up cost a round trip to the bench:
 *  build, flash, ask Michael to power the CPC on, run a CAT, read the
 *  counters back over USB. Five minutes a hypothesis, and he had to be in the
 *  room. Seven faults later that is the thing worth fixing.
 *
 *  So this compiles the FIRMWARE'S OWN fdc.c -- not a reimplementation of it --
 *  against a simulated bus, and drives it with Parados's two access routines
 *  as disassembled from the ROM:
 *
 *      &C95C  send a byte     poll until RQM; if DIO is set, ABANDON the
 *                             write; else write it
 *      &C91C  read bytes      poll until MSR >= C0; take a byte; repeat while
 *                             CB is set
 *
 *  That second one reads the execution phase and the result phase in one
 *  loop, which is why a READ DATA in the capture is 512 data bytes followed
 *  by 7 result bytes with no gap: CB stays set across both.
 *
 *  It models time, because every fault here was a race. The CPC makes a bus
 *  access every ACCESS_US and the card's main loop comes round every PASS_US,
 *  and the two are interleaved by advancing the clock inside the accessors.
 *  A FIFO that is empty when the CPC reads serves the low byte of the port
 *  address, exactly as the PIO program does.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "fdc.h"
#include "upd765.h"
#include "dsk.h"

/*  Measured on the card: 8.85 us a pass with the FDC ticking, and a CPC
 *  polling loop that comes round every 10.25 us (41 T-states at 4 MHz). Both
 *  are overridable, because the interesting question is how much margin
 *  there is rather than whether one particular pair of numbers works. */
static unsigned PASS_US   = 9;
static unsigned ACCESS_US = 10;

/*  Refresh the status from the "interrupt" the instant a data read happens?
 *
 *  The write watcher already sees every I/O cycle, reads included, and the
 *  speech path exploits exactly that: prime_one() reloads a FIFO inside the
 *  ISR because "the CPC reads 4 us after it writes". The question this models
 *  is whether the same trick closes the result-phase race -- Parados tests CB
 *  about 4 us after taking a byte, which is well inside one main-loop pass,
 *  so a status refreshed only by the loop is always one byte out of date.
 *
 *  It does, and the firmware has done it ever since -- so ON is the default,
 *  or a plain `fdcsim fixture.dsk` tests a card that does not exist and
 *  hangs (it did, for days, while the README offered it as the check). Pass
 *  0 as the fourth argument to watch the race the refresh closed. */
static int ISR_REFRESH = 1;

/*  Sectors and answers through the DMA stream (fdc_stream_next), as the
 *  firmware does since 2026-11-19; FDCSIM_STREAM=0 stages them a byte at a
 *  time, the way it did before, for comparison. */
static int STREAM = 1;

/*  ---- the simulated read responders -------------------------------- */
#define FIFO_N 4
typedef struct { uint8_t b[FIFO_N]; unsigned n; } fifo_t;
static fifo_t f_msr, f_data;
static int    lent_on;
static uint32_t rd[2], rd_starved[2];
static uint32_t rx_dropped[2];

/*  **The RX side, which this used to leave out, and that is why it passed a
 *  deadlock the card hit on the first try.**
 *
 *  Each responder reports a completed read by pushing a word, and the card
 *  counts those words -- `fdc_rd[]` -- only when the main loop DRAINS them.
 *  fdc.c reconciles `staged` against that count, so the count is not a
 *  statistic here, it is the other half of a handshake.
 *
 *  Two properties of the real thing matter and neither was modelled:
 *
 *    * it LAGS. The count advances when the loop drains, not when the CPC
 *      reads, so within a pass the CPC can take several bytes that `staged`
 *      does not know about yet.
 *    * it DROPS. The FIFO is four deep and the program uses `push noblock`,
 *      so a CPC reading faster than the loop drains loses events outright --
 *      and a lost event is a byte `staged` is never told about.
 *
 *  This modelled the count as instantaneous and lossless, which quietly
 *  guaranteed the handshake could never fail. */
static fifo_t rxev[2];

static void rx_event(unsigned which)
{
    /*  push noblock: full means the event is thrown away, not queued. */
    if (rxev[which].n < FIFO_N) rxev[which].b[rxev[which].n++] = 0;
    else                        rx_dropped[which]++;
}

/*  What fdc_drain_reads() does on the card: move what the responders reported
 *  into the counts the firmware reads. */
static void rx_drain(void)
{
    for (unsigned j = 0; j < 2; j++) {
        rd[j] += rxev[j].n;
        rxev[j].n = 0;
    }
}

static int fifo_put(fifo_t *f, uint8_t v)
{ if (f->n >= FIFO_N) return 0; f->b[f->n++] = v; return 1; }

static int fifo_get(fifo_t *f, uint8_t *v)
{
    unsigned i;
    if (!f->n) return 0;
    *v = f->b[0];
    for (i = 1; i < f->n; i++) f->b[i-1] = f->b[i];
    f->n--;
    return 1;
}

/*  The data register's DMA stream (cpc_bus_fdc_stream): a run waiting to be
 *  written into the FIFO, moved in the moment there is room -- the channel is
 *  paced by the FIFO and takes a few bus cycles, well inside one CPC access. */
static uint8_t  sq[1024];
static unsigned sq_n, sq_at;
static unsigned runs;

static void dma_move(void)
{
    while (sq_n && f_data.n < FIFO_N) { fifo_put(&f_data, sq[sq_at++]); sq_n--; }
}

int cpc_bus_fdc_stream(const uint8_t *src, unsigned n)
{
    if (!lent_on || sq_n || !n || n > sizeof sq) return 0;
    memcpy(sq, src, n); sq_n = n; sq_at = 0; runs++;
    dma_move();
    return 1;
}
int cpc_bus_fdc_streaming(void) { return sq_n != 0; }

void cpc_bus_fdc_lend(int on) { lent_on = !!on; f_msr.n = f_data.n = 0; sq_n = 0; }
int  cpc_bus_fdc_lent(void)   { return lent_on; }
/*  fdc_bus_reset() empties both FIFOs in place since 2026-11-17, keeping the
    loan, instead of handing it back and lending again. */
void cpc_bus_fdc_clear_fifos(void) { if (lent_on) { f_msr.n = f_data.n = 0; sq_n = 0; } }
void cpc_bus_fdc_drop_data(void)   { if (lent_on) { sq_n = 0; rx_drain(); f_data.n = 0; } }
int  cpc_bus_speech_needs(uint16_t addr) { (void)addr; return 1; }
void cpc_bus_fdc_return_now(void) { cpc_bus_fdc_lend(0); }
unsigned cpc_bus_fdc_data_level(void) { return lent_on ? f_data.n + sq_n : 0; }

void cpc_bus_fdc_counts(uint32_t *a, uint32_t *b, uint32_t *c, uint32_t *d)
{
    if (a) *a = rd[0];
    if (b) *b = rd_starved[0];
    if (c) *c = rd[1];
    if (d) *d = rd_starved[1];
}

/*  The status responder's DMA feeder (cpc_bus.c, msr_feed, since 2026-11-17):
 *  once a status is published, every read the CPC takes is replaced within a
 *  few bus cycles, so the FIFO is never found empty between publishes. */
static uint8_t held; static int ever;

void cpc_bus_fdc_msr(uint8_t msr)
{
    if (!lent_on) return;
    if (ever && msr == held) {
        while (fifo_put(&f_msr, msr)) ;
        return;
    }
    rx_drain();                     /* collect the events before the clear */
    f_msr.n = 0;
    while (fifo_put(&f_msr, msr)) ;
    held = msr; ever = 1;
}

void cpc_bus_fdc_fill_data(void)
{
    if (!lent_on) return;
    rx_drain();                     /* fdc_drain_reads(), as on the card */
    if (cpc_bus_fdc_streaming()) return;
    if (STREAM && fdc_stream_next()) return;
    while (f_data.n < FIFO_N) {
        if (!fdc_data_ready()) break;
        fifo_put(&f_data, fdc_next_byte());
    }
}

/*  Weak so this builds against an fdc.c that predates the hook -- which is
 *  how the bug it fixes was reproduced before the fix existed. */
__attribute__((weak)) void fdc_isr_after_data_write(void) {}

/*  ---- the clock, and the CPC's side of the bus ---------------------- */
static uint64_t t_us, next_pass;

/*  **Writes reach the controller a pass late, as on the card.**
 *
 *  The bus watcher's interrupt only QUEUES a write; cpc_bus_poll() applies it
 *  when the main loop comes round, and fdc_tick() publishes the status after
 *  that. This used to call fdc_bus_write() the instant the CPC wrote, which
 *  made the card look like a real controller in exactly the window where it
 *  is not one: between the last command byte and the next status poll, a
 *  real uPD765 has dropped RQM, and the card is still showing the command
 *  phase's 90. AMSDOS reads that as "no execution phase" -- see am_read. */
#define WQ 64
static struct { uint16_t port; uint8_t v; } wq[WQ];
static unsigned wq_n;

static void drain_writes(void)
{
    for (unsigned i = 0; i < wq_n; i++) fdc_bus_write(wq[i].port, wq[i].v);
    wq_n = 0;
}

static void advance(unsigned dt)
{
    t_us += dt;
    while (next_pass <= t_us) {
        drain_writes();                 /* cpc_bus_poll(), then ...      */
        fdc_tick();                     /* ... the controller's own pass */
        next_pass += PASS_US;
    }
}

/*  **The bus interrupt, late once.** On the card the watcher's interrupt
 *  queues a write AND drops RQM for it in one go (fdc_isr_after_data_write),
 *  normally well inside the 3-4 us before FutureOS's next status poll. Set
 *  this and the next data-register write is handled only after the CPC's
 *  next DATA read: the poll in between sees the old status, and that read
 *  finds nothing -- the race that hung FutureOS's seek wait on the bench
 *  (2026-11-19). The write cannot reach the main loop before the interrupt
 *  has queued it, so it is held here, not in wq. */
static int late_isr, starve_zero;
static struct { int on; uint16_t port; uint8_t v; } late_w;

static uint8_t cpc_in(uint16_t port)
{
    uint8_t v;
    const int which = (port == FDC_DATA);
    fifo_t *f = which ? &f_data : &f_msr;
    fdc_isr_port_seen(port);              /* the watcher sees every access */
    advance(ACCESS_US);
    rx_event(which);
    if (!fifo_get(f, &v)) {
        rd_starved[which]++;
        /*  The PIO serves the address's low byte -- or &00 on the Vortex
         *  pair, whose machines shift the address into the top half
         *  (repoint() in cpc_bus.c). */
        v = starve_zero ? 0 : (uint8_t)(port & 0xFF);
    }
    if (which) dma_move();                /* the stream refills at once */
    else if (lent_on && ever) while (fifo_put(&f_msr, held)) ;   /* the feeder */
    if (which && late_w.on) {             /* the interrupt catches up */
        late_w.on = 0;
        if (wq_n < WQ) { wq[wq_n].port = late_w.port; wq[wq_n].v = late_w.v; wq_n++; }
        if (ISR_REFRESH) fdc_isr_after_data_write();
    }
    /*  The watcher's interrupt, modelled: a read of the data register is an
     *  I/O cycle the ISR sees, so it can recompute and reload the status
     *  before the CPC's next access. */
    if (which && ISR_REFRESH) fdc_isr_after_data_read();
    return v;
}

static void cpc_out(uint16_t port, uint8_t v)
{
    fdc_isr_port_seen(port);
    advance(ACCESS_US);
    if (port == FDC_DATA && late_isr) {
        late_isr = 0;
        late_w.on = 1; late_w.port = port; late_w.v = v;
        return;
    }
    if (wq_n < WQ) { wq[wq_n].port = port; wq[wq_n].v = v; wq_n++; }
    /*  The watcher's interrupt sees the write the moment it happens, even
     *  though the controller only gets it a pass later. */
    if (port == FDC_DATA && ISR_REFRESH) fdc_isr_after_data_write();
}

/*  ---- Parados, as disassembled ------------------------------------- */
static uint64_t spin_limit = 2000000;     /* us before we call it a hang */
static const char *fail;

static int pd_send(uint8_t b)
{
    const uint64_t t0 = t_us;
    for (;;) {
        const uint8_t msr = cpc_in(FDC_MSR);
        if (msr & 0x80) {                         /* RQM */
            if (msr & 0x40) return 0;             /* DIO set: abandon (&C966) */
            cpc_out(FDC_DATA, b);
            return 1;
        }
        if (t_us - t0 > spin_limit) { fail = "send: RQM never came"; return -1; }
    }
}

static int pd_read(uint8_t *buf, unsigned max)
{
    unsigned n = 0;
    const uint64_t t0 = t_us;
    for (;;) {
        const uint8_t msr = cpc_in(FDC_MSR);
        if (msr >= 0xC0) {
            if (n < max) buf[n] = cpc_in(FDC_DATA);
            else         (void)cpc_in(FDC_DATA);
            n++;
            if (!(cpc_in(FDC_MSR) & 0x10)) return (int)n;   /* CB clear */
            continue;
        }
        if (t_us - t0 > spin_limit) {
            static char why[160];
            snprintf(why, sizeof why,
                     "read: MSR never reached C0 (took %u, msr now %02x, "
                     "fifo level %u, published %02x)",
                     n, msr, f_data.n, fdc_published_msr_for_test());
            fail = why; return -1;
        }
    }
}

/*  AMSDOS's sector transfer, &C6E5-&C6EE, as disassembled:
 *
 *      C6E5  in a,(c) / jp p,&C6E5     wait for RQM
 *      C6EA  and &20 / jr nz,&C6DF     EXM set: read a sector byte, loop
 *      C6EE  ret                       EXM clear: the execution phase is over
 *
 *  Its FIRST poll comes about 15 us after the last command byte, and if that
 *  poll sees RQM set with EXM clear it returns having read nothing -- and the
 *  caller hands the whole sector to the result reader, which stores it in a
 *  seven-byte buffer at &BE4C and runs through the stack into screen memory.
 *  That is the crash with dots on the screen, and it is why this exists: the
 *  result reader alone accepts a sector without complaint.  */
static int am_read(uint8_t *buf, unsigned max)
{
    unsigned n = 0;
    const uint64_t t0 = t_us;
    advance(15);                        /* C6D5..C6DD between OUT and IN */
    for (;;) {
        const uint8_t msr = cpc_in(FDC_MSR);
        if (msr & 0x80) {
            if (!(msr & 0x20)) return (int)n;
            if (n < max) buf[n] = cpc_in(FDC_DATA); else (void)cpc_in(FDC_DATA);
            n++;
            continue;
        }
        if (t_us - t0 > spin_limit) { fail = "sector loop: RQM never came"; return -1; }
    }
}

/*  ---- FutureOS, as disassembled ------------------------------------ */

/*  ROM B's status wait: `in a,(c) / rla / jr nc,back` -- RQM only. Unlike
 *  Parados's sender it never looks at DIO before writing. */
static int fos_wait_rqm(void)
{
    const uint64_t t0 = t_us;
    while (!(cpc_in(FDC_MSR) & 0x80))
        if (t_us - t0 > spin_limit) { fail = "FutureOS: RQM never came"; return 0; }
    return 1;
}

static int fos_send(uint8_t b)
{
    if (!fos_wait_rqm()) return 0;
    cpc_out(FDC_DATA, b);
    return 1;
}

/*  SEEK and the seek wait, ROM B &C07E-&C0C4:
 *
 *      C07E  wait RQM, out &0F; wait RQM, out d; wait RQM, out e   SEEK
 *      C0A1  wait RQM, out &08                         SENSE INTERRUPT STATUS
 *      C0AD  wait RQM, in a,(c)                        ST0
 *      C0B7  wait RQM, in l,(c)                        PCN -- read even when
 *                                                      SENSE INT answered one
 *                                                      byte, 80
 *      C0C0  bit 5,a / jr z,&C0A1                      until SEEK END
 *
 *  `late` makes the interrupt late for the first SENSE INT's opcode. Returns
 *  the number of SENSE INTs it took, or 0 for a hang. */
static unsigned fos_seek(uint8_t track, int late, uint8_t *st0, uint8_t *pcn)
{
    static const unsigned most = 1000;
    unsigned n;
    if (!fos_send(0x0F) || !fos_send(0x00) || !fos_send(track)) return 0;
    for (n = 1; n <= most; n++) {
        uint8_t a, l;
        if (!fos_wait_rqm()) return 0;
        if (late && n == 1) late_isr = 1;
        cpc_out(FDC_DATA, 0x08);
        if (!fos_wait_rqm()) return 0;
        a = cpc_in(FDC_DATA);
        if (!fos_wait_rqm()) return 0;
        l = cpc_in(FDC_DATA);
        if (a & 0x20) { *st0 = a; *pcn = l; return n; }
    }
    fail = "FutureOS: SEEK END never came -- the seek wait loops for ever";
    return 0;
}

/*  READ DATA and its sector, the way ROM B does it (&C1xx sends the command,
 *  then `jp (hl)` into the dispatch at &FE10):
 *
 *      FE10  dec c / in l,(c) / inc c / jp (hl)      H = &FE: jump on the status
 *      FEF0  in a,(c) / ld (de),a / inc de           F0: a sector byte
 *            dec c / in l,(c) / inc c / jp (hl)
 *      FE10, FE30, FE50, FE70                        not ready: poll again
 *      FED0  jp &C1C4                                D0: the seven result bytes,
 *                                                    each after waiting for RQM
 *      FE00, FE90, FEE0  jp &EF7F                    &00 (an empty status read on
 *                                                    the Vortex pair) and the
 *                                                    rest: the sector given up
 *
 *  `waits` counts the times it had to poll inside the sector -- each one is a
 *  moment the card's status had to change in time, from the bus interrupt.
 *  Returns the bytes taken (512 when all is well) or -1. */
static int fos_read_sector(uint8_t r, uint8_t *buf, uint8_t *res, unsigned *waits)
{
    const uint8_t cmd[9] = { 0x46, 0, 0, 0, r, 2, r, 0x2A, 0xFF };
    const uint64_t t0 = t_us;
    unsigned got = 0, k, in_wait = 0;
    uint8_t l;
    for (k = 0; k < 9; k++) if (!fos_send(cmd[k])) return -1;
    l = cpc_in(FDC_MSR);
    for (;;) {
        if (t_us - t0 > spin_limit) { fail = "FutureOS sector: never finished"; return -1; }
        switch (l) {
            case 0xF0:
                if (got < 600) buf[got] = cpc_in(FDC_DATA); else (void)cpc_in(FDC_DATA);
                got++; in_wait = 0;
                advance(5);                         /* ld (de),a / inc de / dec c */
                l = cpc_in(FDC_MSR);
                advance(2);                         /* inc c / jp (hl) */
                continue;
            case 0x10: case 0x30: case 0x50: case 0x70:
                if (got && got < 512 && !in_wait) { (*waits)++; in_wait = 1; }
                advance(2);
                l = cpc_in(FDC_MSR);
                continue;
            case 0xD0:
                for (k = 0; k < 7; k++) {
                    if (!fos_wait_rqm()) return -1;
                    res[k] = cpc_in(FDC_DATA);
                }
                return (int)got;
            default: {
                static char why[96];
                snprintf(why, sizeof why, "FutureOS sector: status %02x after %u bytes -> "
                         "&FE%02X, %s", l, got, l,
                         (l == 0x00 || l == 0x90 || l == 0xE0) ? "the sector given up (&EF7F)"
                                                               : "a jump into nothing");
                fail = why;
                return -1;
            }
        }
    }
}

/*  ---- the oracle's command list ------------------------------------ */
typedef struct { const char *name; unsigned n; uint8_t b[9]; unsigned expect; } cmd_t;

static const cmd_t script[] = {
    { "SPECIFY",     3, {0x03,0xA1,0x03},                          0 },
    { "SPECIFY",     3, {0x03,0xB1,0x03},                          0 },
    { "RECALIBRATE", 2, {0x07,0x00},                               0 },
    { "SENSE INT",   1, {0x08},                                    2 },
    { "READ ID",     2, {0x4A,0x00},                               7 },
    { "READ DATA",   9, {0x66,0,0,0,0xC1,0x02,0xC1,0x2A,0xFF},   512 },
    { "READ DATA",   9, {0x66,0,0,0,0xC2,0x02,0xC2,0x2A,0xFF},   512 },
    { "READ DATA",   9, {0x66,0,0,0,0xC3,0x02,0xC3,0x2A,0xFF},   512 },
    { "READ DATA",   9, {0x66,0,0,0,0xC4,0x02,0xC4,0x2A,0xFF},   512 },
};

static int trace_mode(const char *path, dsk_t *disc);

int main(int argc, char **argv)
{
    dsk_t d; uint8_t *img; long n; FILE *f;
    uint8_t buf[600];
    unsigned i, bad = 0;

    if (argc < 2) { puts("usage: fdcsim <image.dsk> [pass_us] [access_us] [isr_refresh 1|0]"); return 2; }
    if (argc > 2) PASS_US   = (unsigned)atoi(argv[2]);
    if (argc > 3) ACCESS_US = (unsigned)atoi(argv[3]);
    if (argc > 4) ISR_REFRESH = atoi(argv[4]);
    if (getenv("FDCSIM_STREAM")) STREAM = atoi(getenv("FDCSIM_STREAM"));

    f = fopen(argv[1], "rb");
    if (!f) { printf("cannot read %s\n", argv[1]); return 1; }
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    img = malloc((size_t)n);
    if (fread(img, 1, (size_t)n, f) != (size_t)n) { puts("short read"); return 1; }
    fclose(f);
    if (dsk_open(&d, img, (uint32_t)n) != DSK_OK) { puts("bad image"); return 1; }

    if (argc > 2 && argv[2][0] == '-' && argv[2][1] == 't') {
        if (argc < 4) { puts("usage: fdcsim <image.dsk> -t <trace.txt>"); return 2; }
        return trace_mode(argv[3], &d);
    }

    fdc_init();
    fdc_image_attach_for_test(&d);
    fdc_reads(1);

    printf("Parados against the card's own fdc.c -- pass %u us, access %u us,"
           " isr refresh %s\n\n", PASS_US, ACCESS_US, ISR_REFRESH ? "ON" : "off");
    printf("%-13s %-5s %-7s %s\n", "command", "sent", "bytes", "result / note");

    for (i = 0; i < sizeof script / sizeof script[0] && !fail; i++) {
        const cmd_t *c = &script[i];
        unsigned k; int sent = 1, got = 0;
        for (k = 0; k < c->n && sent == 1; k++) sent = pd_send(c->b[k]);
        if (sent <= 0) {
            printf("%-13s %-5s %-7s %s\n", c->name,
                   sent == 0 ? "ABORT" : "HANG", "-",
                   sent == 0 ? "the sender gave up: DIO was set" : fail);
            bad++; break;
        }
        if (c->expect == 512) {
            /*  The sector through AMSDOS's own loop, then the result through
             *  the result reader -- separately, as the ROM does it. Anything
             *  but 512 then 7 is the crash. */
            int res;
            got = am_read(buf, sizeof buf);
            if (got < 0) { printf("%-13s %-5s %-7s %s\n", c->name, "ok", "-", fail); bad++; break; }
            res = pd_read(buf + 512, sizeof buf - 512);
            if (res < 0) { printf("%-13s %-5s %-7s %s\n", c->name, "ok", "-", fail); bad++; break; }
            if (got != 512 || res != 7) {
                printf("%-13s %-5s %-7d *** the sector loop took %d bytes and the "
                       "result reader %d -- AMSDOS overruns its 7-byte buffer\n",
                       c->name, "ok", got, got, res);
                bad++; break;
            }
        } else if (c->expect) {
            got = pd_read(buf, sizeof buf);
            if (got < 0) { printf("%-13s %-5s %-7s %s\n", c->name, "ok", "-", fail); bad++; break; }
        }
        printf("%-13s %-5s %-7d ", c->name, "ok", got);
        /*  For a sector read, check the BYTES and not just how many.
         *
         *  Counting alone would pass a staging bug that duplicated a byte or
         *  delivered the FIFO out of order, and ordering is the one thing
         *  four-deep staging could plausibly get wrong. The sector is
         *  compared against dsk.c's own view of the image, which the trace
         *  replay in upd765_test independently agrees with. */
        if (c->expect == 512) {
            dsk_track_t t; const dsk_sector_t *sec; const uint8_t *want;
            if (dsk_track(&d, 0, 0, &t) == DSK_OK
                && (sec = dsk_find(&t, c->b[4])) != 0
                && (want = dsk_data(&d, sec)) != 0) {
                unsigned k, wrong = 0, first = 0;
                for (k = 0; k < 512; k++)
                    if (buf[k] != want[k]) { if (!wrong) first = k; wrong++; }
                if (wrong) {
                    printf("*** %u of 512 sector bytes wrong, first at %u "
                           "(got %02x, want %02x)\n",
                           wrong, first, buf[first], want[first]);
                    bad++; continue;
                }
            }
        }
        if (c->expect && (unsigned)got != c->expect) {
            printf("*** WRONG: expected %u\n", c->expect); bad++;
        } else if (c->expect >= 7) {
            const unsigned r = c->expect == 512 ? 512u : (unsigned)got - 7;
            printf("%02x %02x %02x %02x %02x %02x %02x%s\n",
                   buf[r], buf[r+1], buf[r+2], buf[r+3], buf[r+4], buf[r+5], buf[r+6],
                   c->expect == 519 ? "   512 data bytes all correct" : "");
        } else puts("");
    }

    /*  A CPC that dies half way through a result, then resets. CP/M did it
     *  on 2026-11-04: four of the result's bytes stayed in the data FIFO and
     *  the status stayed D0 -- "result waiting" -- over a controller the
     *  peripheral reset had made idle, and the next disc ROM to boot read
     *  them. After &F8FF the card must say 80 and hold nothing. */
    if (!bad) {
        static const uint8_t rd[9] = { 0x66, 0, 0, 0, 0xC1, 2, 0xC1, 0x2A, 0xFF };
        uint8_t tmp[600];
        int k, n = 0;
        const uint64_t t0 = t_us;
        for (k = 0; k < 9; k++) if (pd_send(rd[k]) != 1) break;
        if (am_read(tmp, sizeof tmp) == 512)
            while (n < 3 && t_us - t0 < spin_limit)
                if (cpc_in(FDC_MSR) >= 0xC0) { (void)cpc_in(FDC_DATA); n++; }
        advance(PASS_US * 4);               /* the loop restages the rest */
        fdc_bus_reset();                    /* &F8FF, as cpc_bus_poll() hands it over */
        advance(PASS_US * 4);
        {   const uint8_t  m   = fdc_published_msr_for_test();
            const unsigned lvl = cpc_bus_fdc_data_level();
            printf("reset mid-result: read 3 of 7, then &F8FF -> status %02x, "
                   "%u bytes still staged%s\n", m, lvl,
                   (m == 0x80 && !lvl) ? "" : "   *** STALE");
            if (m != 0x80 || lvl) bad++;
        }
    }

    {   uint32_t mr, ms, dr, ds;
        cpc_bus_fdc_counts(&mr, &ms, &dr, &ds);
        printf("\nstatus reads %u (starved %u, %.1f%%)   data reads %u (starved %u)\n",
               mr, ms, mr ? 100.0 * ms / mr : 0.0, dr, ds);
        printf("simulated time: %.1f ms   runs by DMA: %u\n", t_us / 1000.0, runs);
        if (ds) { puts("*** a starved DATA read means the CPC took the port address "
                       "for a byte"); bad++; }
    }

    /*  **FutureOS's seek wait**, on time and with the interrupt late once,
     *  on both port pairs. Run after the counts above, because FutureOS reads
     *  a second byte after a one-byte SENSE INT, and a late interrupt starves
     *  a read on purpose: both are starved data reads that the Parados run
     *  must not have. At the card's own speed: a pass every 33 us ('n' on the
     *  6128, 2026-11-19), FutureOS's tight loops an access every 4 us.
     *
     *  With the interrupt late, the first SENSE INT's ST0 is read before it
     *  exists, and its two bytes come one read late. What FutureOS does next
     *  depends on what the empty read served:
     *
     *    * the Vortex pair, drive E: &00, bit 5 clear, so it asks again with
     *      the PCN still queued. The card used to take that for a new command
     *      with the old answer still in front of it, report "nothing pending"
     *      (80) from then on, and FutureOS waited for ever: `LISP.64K` from
     *      drive E on the 6128, 2026-11-19. Now it must finish, at the track.
     *    * the Amstrad pair: &7F, bit 5 SET, so FutureOS stops at once with a
     *      PCN that is really ST0. Nothing on the card can take back a byte
     *      the CPC has read; what it must not do is leave the real PCN queued
     *      in front of the next command's answer.
     *
     *  Either way the READ ID after it must come back whole, for the track
     *  sought, sent the way FutureOS sends (RQM only). */
    if (!bad) {
        const unsigned pass = PASS_US, acc = ACCESS_US;
        static const uint8_t tracks[2] = { 5, 39 };
        unsigned pair, late, k;
        PASS_US = 33; ACCESS_US = 4;
        puts("");
        for (pair = 0; pair < 2 && !bad; pair++)
          for (late = 0; late < 2 && !bad; late++)
            for (k = 0; k < 2 && !bad; k++) {
                uint8_t st0 = 0, pcn = 0, id[16];
                unsigned n;
                int got, ok;
                starve_zero = (pair == 1);
                n = fos_seek(tracks[k], (int)late, &st0, &pcn);
                printf("FutureOS, %-7s pair, seek to %2u, interrupt %-9s: ",
                       pair ? "Vortex" : "Amstrad", tracks[k], late ? "late once" : "on time");
                if (!n) { printf("%s\n", fail); bad++; break; }
                /*  The one outcome the card cannot prevent -- see above. */
                ok = pcn == tracks[k] || (late && !starve_zero && st0 == 0x7F);
                printf("%u SENSE INT%s ST0 %02x PCN %2u%s", n, n == 1 ? ", " : "s,",
                       st0, pcn, pcn == tracks[k] ? "" :
                       ok ? " (ST0 was the empty read's &7F)" : "   *** WRONG TRACK");
                if (!ok) { bad++; puts(""); break; }
                if (!fos_send(0x4A) || !fos_send(0x00) ||
                    (got = pd_read(id, sizeof id)) != 7 || id[3] != tracks[k]) {
                    printf("\n   *** the READ ID after it: %s\n",
                           fail ? fail : "wrong -- stale bytes in the FIFO");
                    bad++; break;
                }
                printf(";  READ ID after: C=%u\n", id[3]);
            }
        starve_zero = 0;
        PASS_US = pass; ACCESS_US = acc;
    }

    /*  **FutureOS's sector read, against a slow main loop.** Four sectors of
     *  track 0 through ROM B's status dispatch, with a main-loop pass of 33 us
     *  (the 6128's) and then 70 us (a long one), on the Vortex pair. Every
     *  byte is checked. With the DMA stream the sector is in front of the CPC
     *  whole, so FutureOS never waits inside it; staged a byte at a time it
     *  waits whenever a pass outlasts the four queued bytes, and each wait is
     *  a status change the bus interrupt must make within ~8 us -- the race
     *  that garbled LISP.64K's images on 2026-11-19. */
    if (!bad) {
        const unsigned pass = PASS_US, acc = ACCESS_US;
        static const unsigned passes[2] = { 33, 70 };
        unsigned pi, r;
        ACCESS_US = 4; starve_zero = 1;
        puts("");
        fdc_image_attach_for_test(&d);      /* the &F8FF test above detached it */
        if (pd_send(0x0F) != 1 || pd_send(0) != 1 || pd_send(0) != 1) bad++;   /* SEEK 0 */
        {   uint8_t st0, pcn; if (!bad && !fos_seek(0, 0, &st0, &pcn)) bad++; }
        for (pi = 0; pi < 2 && !bad; pi++) {
            unsigned waits = 0, wrong = 0;
            PASS_US = passes[pi];
            for (r = 0xC1; r <= 0xC4 && !bad; r++) {
                uint8_t buf[600], res[7];
                const int got = fos_read_sector((uint8_t)r, buf, res, &waits);
                dsk_track_t t; const dsk_sector_t *sec; const uint8_t *want;
                if (got != 512) {
                    printf("FutureOS sector %02X, pass %u us: %s\n", r, passes[pi],
                           got < 0 ? fail : "not 512 bytes");
                    if (got >= 0) printf("   took %d, result %02x %02x %02x %02x %02x %02x %02x\n",
                                         got, res[0], res[1], res[2], res[3], res[4], res[5], res[6]);
                    bad++; break;
                }
                if (dsk_track(&d, 0, 0, &t) == DSK_OK && (sec = dsk_find(&t, (uint8_t)r)) &&
                    (want = dsk_data(&d, sec)))
                    for (unsigned k = 0; k < 512; k++) wrong += buf[k] != want[k];
                if (res[0] != 0x40 || res[1] != 0x80 || res[5] != r) wrong++;
            }
            if (bad) break;
            printf("FutureOS sectors C1-C4, pass %2u us, %s: %u wait%s inside a sector, "
                   "%u wrong byte%s%s\n", passes[pi],
                   STREAM ? "by DMA  " : "by bytes", waits, waits == 1 ? "" : "s",
                   wrong, wrong == 1 ? "" : "s",
                   (wrong || (STREAM && waits)) ? "   ***" : "");
            if (wrong || (STREAM && waits)) bad++;
        }
        starve_zero = 0;
        PASS_US = pass; ACCESS_US = acc;
    }
    printf("\n%s\n", bad ? "*** FAILED ***" : "the whole sequence went through");
    return bad ? 1 : 0;
}

/*  ---- trace mode -----------------------------------------------------
 *
 *  Replay a capture's accesses and compare, at EVERY ONE, the status this
 *  card would be showing against the status the real controller showed.
 *
 *  The captures in emu/traces record the Main Status Register beside each access to
 *  the data register -- the tap on &FB7E keeps the last value read, so the
 *  figure in each line is what the CPC had just been told. That makes the
 *  capture a per-access oracle for the status and not only for the bytes,
 *  which is the one comparison that can distinguish "we answer differently"
 *  from "something went wrong somewhere".
 *
 *  Driven by the trace rather than by the Parados model: the point here is
 *  agreement with real hardware, so the accesses are the real ones.
 */
static int trace_mode(const char *path, dsk_t *disc)
{
    FILE *f = fopen(path, "r");
    char line[64];
    unsigned ln = 0, checks = 0, bad = 0, msr_bad = 0, byte_bad = 0;
    unsigned rotational = 0;
    /*  The command the capture is in, and which result byte this is. READ
        ID's record number (result byte 5) is the sector that happened to be
        under the head, which is rotation and not logic -- upd765_test makes
        the same allowance. Without it every capture with a READ ID in it
        "failed" here, for as long as this mode has existed. */
    uint8_t cmd = 0;
    int res_i = -1;

    if (!f) { printf("cannot read %s\n", path); return 1; }
    fdc_init();
    fdc_image_attach_for_test(disc);
    fdc_reads(1);

    printf("replaying %s and comparing the status at every access\n\n", path);
    while (fgets(line, sizeof line, f)) {
        unsigned v, msr;
        char k;
        ln++;
        if (sscanf(line, "%c %x %x", &k, &v, &msr) != 3) continue;

        /*  The watcher sees the access -- which is what claims the loan --
         *  then the card settles, as it would between two CPC accesses. */
        fdc_isr_port_seen(k == 'M' ? FDC_MOTOR : FDC_DATA);
        fdc_tick();

        if (k == 'M') { fdc_bus_write(FDC_MOTOR, (uint8_t)v); continue; }

        {   const uint8_t ours = fdc_published_msr_for_test();
            checks++;
            if (ours != (uint8_t)msr) {
                if (msr_bad < 6)
                    printf("  line %-6u status: real %02x, ours %02x   (%c %02x)\n",
                           ln, msr, ours, k, v);
                msr_bad++; bad++;
            }
        }
        /*  As on the card: the watcher's interrupt sees the write first, then
         *  the controller is handed it. Applied back to back here because a
         *  capture has no timing -- the latency is am_read's business. */
        if (k == 'W') {
            if (!(msr & 0x10u)) { cmd = (uint8_t)(v & 0x1Fu); res_i = -1; }   /* CB clear: an opcode */
            fdc_isr_after_data_write(); fdc_bus_write(FDC_DATA, (uint8_t)v); continue;
        }
        if (k == 'R') {
            uint8_t got;
            if ((msr & 0xF0u) == 0xD0u) res_i++;                 /* a result byte */
            cpc_bus_fdc_fill_data();
            dma_move();                         /* the stream, as in cpc_in() */
            if (!fifo_get(&f_data, &got)) got = 0x7F;
            dma_move();
            rd[1]++;
            fdc_isr_after_data_read();
            if (got != (uint8_t)v && cmd == 0x0Au && res_i == 5) {
                rotational++;                   /* READ ID: whichever sector */
            } else if (got != (uint8_t)v) {
                if (byte_bad < 6)
                    printf("  line %-6u byte  : real %02x, ours %02x\n",
                           ln, v, got);
                byte_bad++; bad++;
            }
        }
    }
    fclose(f);
    printf("\n%u accesses compared: %u status mismatches, %u byte mismatches"
           " (%u READ ID sector numbers differ: rotation, not logic)\n",
           checks, msr_bad, byte_bad, rotational);
    puts(bad ? "*** the card answers differently from the real controller ***"
             : "every status and every byte matches the real controller");
    return bad ? 1 : 0;
}
