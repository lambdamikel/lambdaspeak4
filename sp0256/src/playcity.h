/*  PlayCity -- six more AY channels, in firmware.  GPL-3.
 *
 *  Two YMZ294s, left and right, plus the one CTC channel that matters for
 *  sound: channel 0, which sets their clock. docs/playcity.md has the audit
 *  and the port map; psg.c is the chip.
 *
 *  **Everything here is a write.** The YMZ registers are write-only and the
 *  CTC is written blind, so this needs nothing from the read path -- which
 *  is why PlayCity is tractable where the disc controller is not: the bus
 *  interface's write watcher already catches every I/O write with its full
 *  address, and no PIO state machine is required at all.
 */
#ifndef PLAYCITY_H
#define PLAYCITY_H

#include <stdint.h>
#include "psg.h"

typedef struct {
    psg_t   left, right;
    uint8_t ctc_armed;              /* a CTC control word said a constant follows */
    uint8_t constant;               /* CTC ch0 time constant = the PSG clock      */
    uint8_t clock_set;              /* has the constant ever been written?        */
    uint8_t touched;                /* has anything been written at all?          */
} playcity_t;

void playcity_reset(playcity_t *pc, uint32_t out_hz);

/*  Offer an I/O write. Returns non-zero if the address was PlayCity's, so
 *  the bus dispatch can stop looking. */
int  playcity_write(playcity_t *pc, uint16_t addr, uint8_t data);

/*  One mono sample of both PSGs summed, for the card's single audio path. */
int16_t playcity_sample(playcity_t *pc);

/*  Nothing has been written, so there is nothing to mix. The card should not
 *  spend cycles rendering six silent channels on a machine with no PlayCity
 *  software running. */
static inline int playcity_active(const playcity_t *pc) { return pc->touched; }

/*  The firmware's single instance. */
void    playcity_init(uint32_t out_hz);
int     playcity_bus_write(uint16_t addr, uint8_t data);
int16_t playcity_mix(void);
void    playcity_enable(int on);
void    playcity_silence(void);
uint8_t playcity_status(void);

#endif
