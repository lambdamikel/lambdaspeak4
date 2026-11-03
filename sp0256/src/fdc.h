/*  The disc controller on the bus -- the write half.  LambdaSpeak 4, GPL-3.
 *
 *  `upd765.c` is the controller and knows nothing about a CPC; this is the
 *  card-side glue, the same shape as the bottom of `playcity.c`. Keeping them
 *  apart is what lets `sp0256/host/upd765_test` replay real hardware traces
 *  through the state machine with no bus, no PIO and no card.
 *
 *  **This is the write half only, and that is deliberate.** Writes are free:
 *  the bus interface's write watcher already catches every I/O write with its
 *  full address, so a command reaching the controller needs no new PIO state
 *  machine at all. Reads are the hard half -- AMSDOS polls &FB7E 63,851 times
 *  for one CAT and each answer must land inside the Z80's cycle -- and they
 *  need the page responder that docs/disc-emulation.md specifies.
 *
 *  So until that exists, this is an OBSERVATION path. Real AMSDOS commands
 *  arrive, are decoded and are counted, and the CPC gets no answer. Nothing
 *  the machine can see changes, which is exactly what makes it safe to put on
 *  a working card: it cannot break a disc that is not there, and it proves the
 *  command stream before anything starts driving the data bus.
 */
#ifndef FDC_H
#define FDC_H

#include <stdint.h>

/*  Measured off AMSDOS and Parados in MAME, not taken from documentation --
 *  which disagrees with the machine about A7. docs/disc-emulation.md has the
 *  capture and the access counts.
 *
 *      &FB7E   read    Main Status Register    63,851 reads in one CAT
 *      &FB7F   read    result and data bytes    2,085
 *      &FB7F   write   command and data bytes
 *      &FA7E   write   motor on/off                 4
 */
#define FDC_MSR     0xFB7Eu
#define FDC_DATA    0xFB7Fu
#define FDC_MOTOR   0xFA7Eu

/*  Is this address one we take WRITES for?
 *
 *  The ISR's filter needs this separately from fdc_bus_write(), and the
 *  reason is a fault that has already happened once on this card: PlayCity
 *  was silent on hardware because the ISR only queues what the drain acts on,
 *  and PlayCity was not in that list. cpc_bus_poll() called its handler
 *  faithfully and was never handed a write. Nothing in the device's own path
 *  could report the fault, because none of it ever ran -- only the ISR's
 *  counters knew. Two places must learn a new device's ports, and this is the
 *  second one.
 *
 *  &FB7E is not here: it is read-only, and a write to it is not ours.  */
static inline int fdc_is_write_port(uint16_t addr)
{
    return addr == FDC_DATA || addr == FDC_MOTOR;
}

void fdc_init(void);

/*  Offer an I/O write. Non-zero if the address was ours, so the bus dispatch
 *  can stop looking -- the same contract as playcity_bus_write(). */
int  fdc_bus_write(uint16_t addr, uint8_t data);

/*  &F8FF, the CPC's generic peripheral reset, which AMSDOS writes once at
 *  boot. A real controller is reset by it and so is this one. */
void fdc_bus_reset(void);

void fdc_enable(int on);

/*  What the console prints: writes seen, the phase the controller reached,
 *  and the last commands decoded by name. */
void fdc_report(void);

#endif
