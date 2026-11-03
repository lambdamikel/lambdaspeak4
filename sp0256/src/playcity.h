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

/*  The six addresses, here rather than in playcity.c because the bus
 *  watcher's ISR needs the same test and must not carry a second copy of the
 *  port map.
 *
 *      &F8FF   soft reset -- both PSGs, and the clock back to 2 MHz
 *      &F880   CTC channel 0: the control word, then the time constant
 *      &F988   left  PSG select      &F888   left  write
 *      &F984   right PSG select      &F884   right write
 */
#define PC_RESET   0xF8FFu
#define PC_CTC0    0xF880u
#define PC_L_SEL   0xF988u
#define PC_L_WR    0xF888u
#define PC_R_SEL   0xF984u
#define PC_R_WR    0xF884u

/*  Is this address PlayCity's?
 *
 *  The ISR needs this separately from playcity_write(), because it decides
 *  what earns a queue slot and drops everything else before the drain runs.
 *  Leaving PlayCity out of that filter is what made the first card-side test
 *  silent: cpc_bus_poll() called playcity_bus_write() faithfully on every
 *  write it was handed, and was never handed an &F8xx one. The counter said
 *  so -- half a million cycles "filtered in the ISR", 188 matched -- but
 *  nothing in the PlayCity path could report a fault, because nothing in it
 *  ever ran. */
static inline int playcity_is_port(uint16_t addr)
{
    switch (addr) {
        case PC_RESET: case PC_CTC0:
        case PC_L_SEL: case PC_L_WR:
        case PC_R_SEL: case PC_R_WR: return 1;
        default: return 0;
    }
}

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
int     playcity_mix_active(void);
void    playcity_enable(int on);
void    playcity_silence(void);
uint8_t playcity_status(void);

#endif
