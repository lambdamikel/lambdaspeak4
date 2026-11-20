/*  uPD765 floppy controller emulation.  LambdaSpeak 4, GPL-3.  See upd765.h.
 *
 *  Written against a measurement rather than a datasheet, and the difference
 *  shows in one place above all. Every READ DATA and WRITE DATA a CPC issues
 *  comes back with ST0 = 0x40 and ST1 = 0x80 -- abnormal termination, End of
 *  Cylinder. That looks like a failure and is the normal case: the disc ROM
 *  sets EOT equal to R so exactly one sector moves, and a controller that
 *  reaches EOT terminates with End of Cylinder by definition.
 *
 *  So the rule is implemented, not the observation. finish_transfer() ends at
 *  EOT and sets EN because that is what the part does; the 0x40/0x80 that
 *  AMSDOS and Parados expect falls out of it. Hardcoding the status would
 *  have worked for one sector and broken the moment anything asked for two.
 */
#include <string.h>
#include "upd765.h"
#include "ls4_hot.h"

/*  Status register 0 */
#define ST0_IC_ABNORMAL 0x40u
#define ST0_SEEK_END    0x20u
#define ST0_NR          0x08u       /* drive Not Ready -- no disc          */
#define ST0_IC_INVALID  0x80u
/*  Status register 1 */
#define ST1_EN          0x80u       /* End of Cylinder                     */
#define ST1_ND          0x04u       /* No Data -- id not found, on a READ  */
#define ST1_NW          0x02u       /* Not Writable                        */
#define ST1_MA          0x01u       /* Missing Address Mark                */

/*  With no disc in the drive the controller reports Not Ready, and it does so
 *  in two places that look unrelated until you watch it: a RECALIBRATE still
 *  "ends" so SENSE INTERRUPT STATUS answers SE|NR = 28, and anything that
 *  needs to read answers IC|NR = 48 with ST1 clear -- not the No Data that
 *  a *present* disc gives for a sector that is not on it. Measured, because
 *  guessing produced ST1 = ND here and that was wrong. */
#define ST0_NOTREADY    (ST0_IC_ABNORMAL | ST0_NR)
/*  Status register 2 */
#define ST2_WC          0x10u       /* Wrong Cylinder                      */

/*  Which of a dump's recorded ST1/ST2 bits are errors worth replaying: DE,
 *  OR, ND and MA in ST1, everything in ST2. Not EN -- a dumper reads one
 *  sector at a time, so every sector it saw ended at EOT and nearly every
 *  extended image records ST1 = 80 on perfectly good sectors. */
#define ST1_DUMPED      0x35u
#define ST2_DUMPED      0x7Fu

/*  How many parameter bytes each command takes, by opcode masked to 5 bits.
 *  Only these nine are served; anything else gets the invalid command
 *  response, which is what the real part does and is better than
 *  silently collecting the wrong number of bytes and desynchronising. */
static uint8_t param_count(uint8_t op)
{
    switch (op & 0x1Fu) {
        case 0x03: return 2;        /* SPECIFY                             */
        case 0x04: return 1;        /* SENSE DRIVE STATUS                  */
        case 0x05: return 8;        /* WRITE DATA                          */
        case 0x06: return 8;        /* READ DATA                           */
        case 0x07: return 1;        /* RECALIBRATE                         */
        case 0x08: return 0;        /* SENSE INTERRUPT STATUS              */
        case 0x0A: return 1;        /* READ ID                             */
        case 0x0D: return 5;        /* FORMAT TRACK                        */
        case 0x0F: return 2;        /* SEEK                                */
        default:   return 0xFFu;    /* not ours                            */
    }
}

static void to_result(upd765_t *u, unsigned n)
{
    u->nres = (uint8_t)n;
    u->resi = 0;
    u->phase = UPD_RESULT;
}

static void to_idle(upd765_t *u)
{
    u->phase = UPD_IDLE;
    u->ncmd = u->want = 0;
    u->nres = u->resi = 0;
    u->xfer = 0;
    u->xlen = u->xpos = 0;
}

void upd765_reset(upd765_t *u, dsk_t *disc, int writable)
{
    memset(u, 0, sizeof *u);
    u->disc     = disc;
    u->writable = writable;
    to_idle(u);
}

/*  The status for each phase, as a table in RAM.
 *
 *  This is read from the bus watcher's interrupt, on every read of the data
 *  register, so the function is pinned in SRAM. It was written as a switch,
 *  and GCC turned the switch into a lookup table in .rodata, which is FLASH:
 *  the code ran from SRAM and then fetched its answer through the XIP cache
 *  anyway. Rewritten as a table, it went to flash AGAIN -- GCC promotes a
 *  never-written static array to .rodata -- so it is forced into RAM. */
static uint8_t LS4_HOT_DATA msr_of_phase[UPD_RESULT + 1] = {
    [UPD_IDLE]        = MSR_RQM,                              /* 80 */
    [UPD_CMD]         = MSR_RQM | MSR_CB,                     /* 90 */
    [UPD_EXEC_READ]   = MSR_RQM | MSR_DIO | MSR_EXM | MSR_CB, /* F0 */
    [UPD_EXEC_WRITE]  = MSR_RQM | MSR_EXM | MSR_CB,           /* B0 */
    [UPD_EXEC_FORMAT] = MSR_RQM | MSR_EXM | MSR_CB,           /* B0 */
    [UPD_RESULT]      = MSR_RQM | MSR_DIO | MSR_CB,           /* D0 */
};

uint8_t LS4_HOT(upd765_msr)(const upd765_t *u)
{
    const unsigned ph = (unsigned)u->phase;
    return ph <= (unsigned)UPD_RESULT ? msr_of_phase[ph]
                                      : (uint8_t)(MSR_RQM | MSR_DIO | MSR_CB);
}

void upd765_motor(upd765_t *u, uint8_t b) { u->motor = b; }

/*  The seven result bytes a data transfer ends with: three status registers
 *  and where the head was left. R is the sector just transferred -- NOT the
 *  next one -- which is what both disc ROMs were observed to be told. */
static void data_result(upd765_t *u, uint8_t st0, uint8_t st1, uint8_t st2)
{
    /*  ST0 carries the head and unit the command named, as the part's does:
     *  44 rather than 40 for a read on side 1. Every capture was drive 0,
     *  head 0, so none of them could show it. */
    u->res[0] = (uint8_t)(st0 | (u->cmd[1] & 0x07u));
    u->res[1] = st1; u->res[2] = st2;
    u->res[3] = u->cyl; u->res[4] = u->id_h;
    u->res[5] = u->cur_r; u->res[6] = u->sizecode;
    to_result(u, 7);
}

/*  Point the execution phase at a sector. 0 if it has no data to move.
 *
 *  Two things a copy-protected disc depends on happen here. A sector the dump
 *  recorded as bad -- a data CRC error, a deleted mark -- still hands over its
 *  bytes, as the real part hands over what it read, and the command then ends
 *  on it with those status bits (finish_sector()). And a weak sector, stored
 *  as several copies, hands out the next copy on every read, which is the
 *  only thing a "read it twice, they must differ" check can be told. */
static int begin_sector(upd765_t *u, const dsk_sector_t *s, int writing)
{
    const uint32_t size = s->n < 8u ? 128u << s->n : s->len;
    uint32_t off = 0, len = s->len;

    if (size && len > size && len % size == 0u) {       /* weak: copies */
        if (!writing) off = (u->weak_turn++ % (len / size)) * size;
        len = size;
    }
    u->sec_st1 = writing ? 0u : (uint8_t)(s->st1 & ST1_DUMPED);
    u->sec_st2 = writing ? 0u : (uint8_t)(s->st2 & ST2_DUMPED);
    u->xfer = (uint8_t *)(uintptr_t)dsk_data(u->disc, s);
    if (u->xfer) u->xfer += off;
    u->xlen = len;
    u->xpos = 0;
    return u->xfer != 0 && len != 0u;
}

/*  A sector with nothing behind its id: the dump's own verdict if it has
 *  one, otherwise Missing Address Mark in the data field. */
static void no_data(upd765_t *u)
{
    data_result(u, ST0_IC_ABNORMAL,
                (uint8_t)(u->sec_st1 | (u->sec_st1 | u->sec_st2 ? 0u : ST1_MA)),
                u->sec_st2);
}

/*  A sector has finished moving. Either step on to the next one, or stop --
 *  and stopping at EOT is an End of Cylinder termination, which is the status
 *  every ordinary CPC disc access actually receives. A sector the dump marked
 *  bad stops it first, with the dump's bits instead. */
static void finish_sector(upd765_t *u)
{
    if (u->sec_st1 | u->sec_st2) {
        data_result(u, ST0_IC_ABNORMAL, u->sec_st1, u->sec_st2);
        return;
    }
    if (u->cur_r >= u->eot) {
        data_result(u, ST0_IC_ABNORMAL, ST1_EN, 0);
        return;
    }
    u->cur_r++;
    {
        dsk_track_t t;
        const dsk_sector_t *s;
        if (!u->disc || dsk_track(u->disc, u->pcn, u->head, &t) != DSK_OK ||
            (s = dsk_find(&t, u->cur_r)) == 0) {
            data_result(u, ST0_IC_ABNORMAL, ST1_ND, 0);
            return;
        }
        if (!begin_sector(u, s, u->phase == UPD_EXEC_WRITE)) no_data(u);
    }
}

/*  READ DATA and WRITE DATA share everything but the direction.
 *  Parameters: HD/US, C, H, R, N, EOT, GPL, DTL. */
static void start_transfer(upd765_t *u, int writing)
{
    dsk_track_t t;
    const dsk_sector_t *s;

    u->head     = (uint8_t)(u->cmd[1] & 0x04u ? 1u : 0u);
    u->id_h     = u->cmd[3];
    u->cyl      = u->cmd[2];
    u->cur_r    = u->cmd[4];
    u->sizecode = u->cmd[5];
    u->eot      = u->cmd[6];

    if (!u->disc) { data_result(u, ST0_NOTREADY, 0, 0); return; }
    if (writing && !u->writable) {
        data_result(u, ST0_IC_ABNORMAL, ST1_NW, 0); return;
    }
    if (dsk_track(u->disc, u->pcn, u->head, &t) != DSK_OK) {
        data_result(u, ST0_IC_ABNORMAL, ST1_ND, 0); return;
    }
    /*  The head is where it is; what the command *says* the cylinder is only
     *  has to agree. A disagreement is Wrong Cylinder, which is how a disc
     *  that has been swapped underneath the drive announces itself. */
    if (t.track != u->cyl) {
        data_result(u, ST0_IC_ABNORMAL, ST1_ND, ST2_WC); return;
    }
    if ((s = dsk_find(&t, u->cur_r)) == 0) {
        /*  A READ that cannot find the id says No Data; a WRITE says Missing
         *  Address Mark. They are different registers' worth of the same
         *  disappointment, and the real part really does distinguish them --
         *  40 04 00 for the read, 40 01 00 for the write. */
        data_result(u, ST0_IC_ABNORMAL, writing ? ST1_MA : ST1_ND, 0); return;
    }
    if (!begin_sector(u, s, writing)) { no_data(u); return; }
    u->phase = writing ? UPD_EXEC_WRITE : UPD_EXEC_READ;
}

/*  All parameters are in; do the thing. */
static void execute(upd765_t *u)
{
    switch (u->cmd[0] & 0x1Fu) {
        case 0x03:                              /* SPECIFY: nothing to keep */
            to_idle(u);
            return;

        case 0x07:                              /* RECALIBRATE: seek to 0   */
            u->pcn = 0;
            u->st0_int = (uint8_t)(ST0_SEEK_END | (u->disc ? 0u : ST0_NR));
            to_idle(u);
            return;

        case 0x0F:                              /* SEEK                     */
            u->pcn = u->cmd[2];
            u->st0_int = (uint8_t)(ST0_SEEK_END | (u->disc ? 0u : ST0_NR));
            to_idle(u);
            return;

        case 0x08:                              /* SENSE INTERRUPT STATUS   */
            /*  **With nothing pending, this is an INVALID COMMAND**: ST0 =
             *  80, and ONE result byte rather than two. That is not a detail.
             *
             *  Parados drains pending interrupts the way the part's own
             *  documentation says to -- re-issue SENSE INT until ST0 reads
             *  80, which means "no interrupt left". Disassembled from the ROM
             *  at &C948:
             *
             *      ld a,&08 / call send / call read / cp &80 / jr nz,back
             *
             *  This returned st0_int and then zeroed it, so a second SENSE
             *  INT answered 00 00 -- never 80, so the loop could never end.
             *  It cost a whole evening on the bench: Parados booted from our
             *  ROM, every byte of the handshake matched the capture, SENSE
             *  INT answered 20 00 exactly as the real part had, and the CPC
             *  then polled the status 921,883 times and hung. Nothing was
             *  wrong with any byte we sent; the sequence simply had no end.
             *
             *  The capture never showed it because MAME's run issued SENSE
             *  INT once and moved on, so the second call -- the one that has
             *  to answer 80 -- is not in any trace. Real software on real
             *  hardware found it, which is where the PlayCity $77 came from
             *  too.
             *
             *  st0_int doubles as the pending flag: RECALIBRATE and SEEK both
             *  set SEEK_END in it, so a pending interrupt is never zero. */
            if (!u->st0_int) {
                u->res[0] = ST0_IC_INVALID;
                to_result(u, 1);
                return;
            }
            u->res[0] = u->st0_int;
            u->res[1] = u->pcn;
            u->st0_int = 0;
            to_result(u, 2);
            return;

        case 0x04:                              /* SENSE DRIVE STATUS       */
            /*  Track 0, two-sided, ready. Bit 5 is "ready", bit 4 track 0. */
            u->res[0] = (uint8_t)(0x20u | (u->pcn == 0 ? 0x10u : 0u) |
                                  (u->writable ? 0u : 0x40u));
            to_result(u, 1);
            return;

        case 0x0A: {                            /* READ ID                  */
            dsk_track_t t;
            u->head = (uint8_t)(u->cmd[1] & 0x04u ? 1u : 0u);
            if (!u->disc) {                 /* nothing in the drive     */
                u->cyl = 0; u->head = 0; u->id_h = 0; u->cur_r = 0; u->sizecode = 0;
                data_result(u, ST0_NOTREADY, 0, 0);
                return;
            }
            if (dsk_track(u->disc, u->pcn, u->head, &t) != DSK_OK || t.count == 0) {
                u->cyl = u->pcn; u->id_h = u->head; u->cur_r = 0; u->sizecode = 0;
                data_result(u, ST0_IC_ABNORMAL, ST1_ND, 0);
                return;
            }
            /*  Whichever sector passes the head next. A real controller's
             *  answer depends on rotation -- AMSDOS saw C8 where Parados saw
             *  C3 on the same track -- so stepping round the track is both
             *  honest and repeatable. */
            if (u->readid_at >= t.count) u->readid_at = 0;
            {
                const dsk_sector_t *s = &t.s[u->readid_at++];
                u->cyl = s->c; u->head = s->h; u->id_h = s->h;
                u->cur_r = s->r; u->sizecode = s->n;
            }
            data_result(u, 0, 0, 0);            /* READ ID ends normally    */
            return;
        }

        case 0x06: start_transfer(u, 0); return;    /* READ DATA            */
        case 0x05: start_transfer(u, 1); return;    /* WRITE DATA           */

        /*  FORMAT TRACK -- the one command here with NO measurement behind
         *  it, and it is marked so deliberately.
         *
         *  Neither AMSDOS nor Parados ever issues it: across three traces of
         *  CAT, RUN" and SAVE" it appears zero times. Driving a real one
         *  needed a formatter program, and a formatter program's execution
         *  phase cannot be fed from outside the emulation -- the controller
         *  wants the id fields at the speed the platter turns, and a script
         *  that supplies them between frames earns ST1 = 10, Overrun. So
         *  this is written from the part's specification and the result
         *  bytes are a reasonable guess rather than an observation.
         *
         *  Parameters: HD/US, N, SC, GPL, D. The execution phase then takes
         *  four bytes a sector -- C, H, R, N -- which become the ids.
         *
         *  What it does NOT do is change a track's geometry. A .dsk holds
         *  each track at a fixed size, so formatting to a different sector
         *  count or size would mean moving every track after it. Same
         *  geometry rewrites the ids and fills the data; anything else is
         *  refused rather than silently corrupting the image. */
        case 0x0D: {
            dsk_track_t t;
            if (!u->disc) { data_result(u, ST0_NOTREADY, 0, 0); return; }
            if (!u->writable) {
                data_result(u, ST0_IC_ABNORMAL, ST1_NW, 0); return;
            }
            u->head     = (uint8_t)(u->cmd[1] & 0x04u ? 1u : 0u);
            u->id_h     = u->head;
            u->sizecode = u->cmd[2];
            u->fmt_sc   = u->cmd[3];
            u->fmt_fill = u->cmd[5];
            u->fmt_i    = 0;
            if (dsk_track(u->disc, u->pcn, u->head, &t) != DSK_OK
                || t.count != u->fmt_sc || t.n != u->sizecode) {
                u->cyl = u->pcn; u->cur_r = 0;
                data_result(u, ST0_IC_ABNORMAL, ST1_ND, 0);   /* not in place */
                return;
            }
            u->cyl   = u->pcn;
            u->cur_r = 0;
            u->phase = UPD_EXEC_FORMAT;
            return;
        }

        default:
            u->res[0] = ST0_IC_INVALID;
            to_result(u, 1);
            return;
    }
}

void upd765_write(upd765_t *u, uint8_t b)
{
    switch (u->phase) {
        case UPD_IDLE:
            u->cmd[0] = b;
            u->ncmd   = 1;
            u->want   = param_count(b);
            if (u->want == 0xFFu) {             /* not a command we serve   */
                u->res[0] = ST0_IC_INVALID;
                to_result(u, 1);
                return;
            }
            if (u->want == 0) { execute(u); return; }
            u->phase = UPD_CMD;
            return;

        case UPD_CMD:
            if (u->ncmd < sizeof u->cmd) u->cmd[u->ncmd++] = b;
            if (u->ncmd > u->want) execute(u);  /* opcode plus parameters   */
            return;

        case UPD_EXEC_WRITE:
            if (u->xfer && u->xpos < u->xlen) u->xfer[u->xpos++] = b;
            if (u->xpos >= u->xlen) finish_sector(u);
            return;

        case UPD_EXEC_FORMAT: {
            /*  Four bytes a sector: C, H, R, N. Only R is kept -- the rest
             *  have to match the track that is already there, since the
             *  geometry cannot move. */
            dsk_track_t t;
            u->fmt_id[u->fmt_i & 3u] = b;
            if ((++u->fmt_i & 3u) != 0) return;
            if (dsk_track(u->disc, u->pcn, u->head, &t) == DSK_OK) {
                unsigned k = (u->fmt_i >> 2) - 1u;
                if (k < t.count) {
                    uint8_t *img = (uint8_t *)(uintptr_t)u->disc->img;
                    /*  The id lives in the track header, eight bytes an
                     *  entry from offset 0x18; the data is wherever dsk.c
                     *  said it was. */
                    uint32_t hdr = u->disc->toff[u->pcn * u->disc->sides + u->head];
                    img[hdr + 0x18u + k * 8u + 0] = u->fmt_id[0];
                    img[hdr + 0x18u + k * 8u + 1] = u->fmt_id[1];
                    img[hdr + 0x18u + k * 8u + 2] = u->fmt_id[2];
                    img[hdr + 0x18u + k * 8u + 3] = u->fmt_id[3];
                    memset((uint8_t *)(uintptr_t)dsk_data(u->disc, &t.s[k]),
                           u->fmt_fill, t.s[k].len);
                    u->cur_r = u->fmt_id[2];
                }
            }
            if ((u->fmt_i >> 2) >= u->fmt_sc) data_result(u, 0, 0, 0);
            return;
        }

        default:
            return;                             /* nothing wants it         */
    }
}

/*  **An interrupt is reported when its answer has been READ, not when it has
 *  been computed.**
 *
 *  A real part answers SENSE INT only to a CPU that waited for it, so the
 *  two are the same thing there. The card computes the answer a pass after
 *  the opcode and stages it ahead (fdc.c, fdc_next_byte()), and a CPU that
 *  reads too early -- FutureOS waits for RQM alone, and once in a while the
 *  bus interrupt drops RQM a few microseconds late -- falls a byte behind:
 *  it takes the empty read for ST0 and ST0 for the PCN, and asks again with
 *  the PCN still queued. Here the interrupt had already been cleared, so
 *  every SENSE INT from then on answered 80 and FutureOS's seek wait (ROM B
 *  &C0A1) waited for a SEEK END that could no longer come: `LISP.64K`
 *  started from the card's drive E on a 6128 hung, 2026-11-19.
 *
 *  So fdc.c calls this when a new opcode arrives in front of unread result
 *  bytes, and a SENSE INT that was reporting an interrupt reports it again
 *  next time. Also for a write in the middle of a sector or of an answer the
 *  controller has not handed over yet: FutureOS gives a sector up when a
 *  status read comes back empty (ROM B &FE00 -> &EF7F), and its next command
 *  then has to be one -- a real part would sit in its execution phase and
 *  ignore it, and the card would hand the rest of the old sector to the new
 *  command. A CPU that reads whole answers -- every disc ROM does,
 *  Parados draining SENSE INT until 80 included -- never gets here. */
void upd765_abandon(upd765_t *u)
{
    if ((u->cmd[0] & 0x1Fu) == 0x08u && u->res[0] != ST0_IC_INVALID && !u->st0_int)
        u->st0_int = u->res[0];
    if (u->phase == UPD_EXEC_READ || u->phase == UPD_RESULT) to_idle(u);
}

unsigned upd765_peek(const upd765_t *u, const uint8_t **p)
{
    switch (u->phase) {
        case UPD_EXEC_READ:
            if (!u->xfer || u->xpos >= u->xlen) return 0;
            *p = u->xfer + u->xpos;
            return u->xlen - u->xpos;
        case UPD_RESULT:
            if (u->resi >= u->nres) return 0;
            *p = u->res + u->resi;
            return (unsigned)(u->nres - u->resi);
        default:
            return 0;
    }
}

void upd765_consume(upd765_t *u, unsigned n)
{
    while (n--) (void)upd765_read(u);
}

uint8_t upd765_read(upd765_t *u)
{
    switch (u->phase) {
        case UPD_EXEC_READ: {
            uint8_t v = (u->xfer && u->xpos < u->xlen) ? u->xfer[u->xpos] : 0;
            if (u->xfer && u->xpos < u->xlen) u->xpos++;
            if (u->xpos >= u->xlen) finish_sector(u);
            return v;
        }
        case UPD_RESULT: {
            uint8_t v = u->res[u->resi];
            if (++u->resi >= u->nres) to_idle(u);
            return v;
        }
        default:
            /*  A read with nothing to give. The real part returns the status
             *  register here; returning it is better than returning rubbish
             *  that a polling loop might mistake for data. */
            return upd765_msr(u);
    }
}
