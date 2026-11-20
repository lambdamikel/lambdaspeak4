/*  uPD765 floppy controller, as much of one as a CPC asks for.  GPL-3.
 *
 *  The CPC polls this chip: its INT and DRQ lines are not connected, so the
 *  disc ROM reads the Main Status Register, waits for RQM, and only then
 *  touches the data register. **The controller sets the pace**, which is what
 *  makes this tractable -- nothing here is on a deadline, and a controller
 *  that is not ready simply says so and is waited for.
 *
 *  Four ports, two of which are this file:
 *
 *      &FB7E  read    upd765_msr()     Main Status Register
 *      &FB7F  read    upd765_read()    result and execution-phase bytes
 *      &FB7F  write   upd765_write()   command, parameter and data bytes
 *      &FA7E  write   upd765_motor()   motor on/off, which it only records
 *
 *  Everything it knows about discs it asks `dsk.c` for, so this file has no
 *  idea what a .dsk file looks like and the image can live in PSRAM.
 *
 *  The command set is not from a datasheet. It was measured off AMSDOS and
 *  Parados driving a real controller in MAME -- seven commands, the exact
 *  parameters, the exact result bytes and the exact MSR values at every step.
 *  docs/disc-emulation.md has the capture and emu/fdctrace.lua repeats it.
 */
#ifndef UPD765_H
#define UPD765_H

#include <stdint.h>
#include "dsk.h"

/*  Main Status Register bits, and the five values a CPC actually sees. */
#define MSR_RQM  0x80u              /* ready to move a byte                */
#define MSR_DIO  0x40u              /* 1 = controller to CPU               */
#define MSR_EXM  0x20u              /* execution phase                     */
#define MSR_CB   0x10u              /* command in progress                 */

typedef enum {
    UPD_IDLE,                       /* msr 80: waiting for a command byte  */
    UPD_CMD,                        /* msr 90: collecting parameters       */
    UPD_EXEC_READ,                  /* msr F0: handing over sector data    */
    UPD_EXEC_WRITE,                 /* msr B0: taking sector data          */
    UPD_EXEC_FORMAT,                /* msr B0: taking sector ids           */
    UPD_RESULT                      /* msr D0: handing back the result     */
} upd_phase_t;

typedef struct {
    upd_phase_t phase;
    uint8_t     cmd[9];             /* opcode then up to eight parameters  */
    uint8_t     ncmd, want;
    uint8_t     res[7];
    uint8_t     nres, resi;

    /*  The execution phase points straight into the image: a read hands the
     *  CPC bytes from it, a write puts them back. No copy, because on the
     *  card this is what the DMA will be given. */
    uint8_t    *xfer;
    uint32_t    xlen, xpos;

    /*  What a multi-sector transfer is working through. AMSDOS and Parados
     *  both set EOT equal to R so that exactly one sector moves, but the
     *  general rule is implemented rather than that special case -- which is
     *  what makes the observed End of Cylinder status fall out instead of
     *  being hardcoded. */
    uint8_t     cur_r, eot, head, cyl, sizecode;

    uint8_t     pcn;                /* present cylinder number             */
    uint8_t     st0_int;            /* what the next SENSE INT reports     */
    uint8_t     motor;
    uint8_t     fmt_sc, fmt_fill, fmt_id[4];
    unsigned    fmt_i;              /* FORMAT TRACK: ids taken so far      */
    uint8_t     readid_at;          /* which sector READ ID reports next   */

    /*  What the dump recorded for the sector being transferred, masked to
     *  real errors -- nonzero ends the command on this sector. And which
     *  copy of a weak sector the next read hands out. */
    uint8_t     sec_st1, sec_st2;
    uint8_t     weak_turn;

    /*  The H a result reports: the id's, not the head's. A CPC disc whose
     *  second side carries head-0 ids (Batman Forever's does) is read with
     *  HD = 1 in the command's unit byte and H = 0 in its id bytes, and the
     *  result says 0 as the real part's does. `head` stays the physical one. */
    uint8_t     id_h;

    dsk_t      *disc;               /* NULL = no disc in the drive         */
    int         writable;
} upd765_t;

void    upd765_reset(upd765_t *u, dsk_t *disc, int writable);
uint8_t upd765_msr(const upd765_t *u);
uint8_t upd765_read(upd765_t *u);
void    upd765_write(upd765_t *u, uint8_t b);
/*  The CPU has written while the controller was still giving -- a sector,
 *  or an answer it had not finished reading: back to idle, and if that was a
 *  SENSE INTERRUPT STATUS reporting an interrupt, the interrupt is pending
 *  again. See upd765.c. */
void    upd765_abandon(upd765_t *u);
/*  The bytes upd765_read() would give next, as one run: the rest of the
 *  sector in the execution phase, the rest of the answer in the result
 *  phase, none otherwise. upd765_consume(n) then does what n calls of
 *  upd765_read() would -- it is exactly that. */
unsigned upd765_peek(const upd765_t *u, const uint8_t **p);
void    upd765_consume(upd765_t *u, unsigned n);
void    upd765_motor(upd765_t *u, uint8_t b);

#endif
