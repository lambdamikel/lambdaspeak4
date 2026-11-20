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
/*  dsk_t is an anonymous typedef, so it cannot be forward-declared; the test
 *  hook at the bottom needs the real thing. */
#include "dsk.h"

/*  Measured off AMSDOS and Parados in MAME, not taken from documentation --
 *  which disagrees with the machine about A7. docs/disc-emulation.md has the
 *  capture and the access counts.
 *
 *      &FB7E   read    Main Status Register    63,851 reads in one CAT
 *      &FB7F   read    result and data bytes    2,085
 *      &FB7F   write   command and data bytes
 *      &FA7E   write   motor on/off                 4
 */
/*  **Two places on the bus, one controller.** &FB7E/&FB7F is the Amstrad
 *  pair: the DDI-1, the 664/6128's own controller, and what AMSDOS, Parados
 *  and the 464's VDOS 2.0 use. &FBF6/&FBF7 is the Vortex F1-S/D controller on
 *  a 664/6128 -- its board decodes A3 where the 464's decodes A7 -- and VDOS
 *  2.11 drives a Vortex drive there (&C4E5, &C7C9), beside the machine's own
 *  controller at &FB7E. The motor latch is &FA7E for both. One pair at a
 *  time: fdc_set_vortex() moves the controller, and the 664/6128 build never
 *  leaves the Vortex pair. A variable, in SRAM like everything the bus
 *  interrupt reads -- FDC_DATA is always FDC_MSR + 1, as both boards decode. */
#define FDC_MSR_AMSTRAD 0xFB7Eu
#define FDC_MSR_VORTEX  0xFBF6u
extern volatile uint16_t fdc_msr_port;
#define FDC_MSR     ((uint16_t)fdc_msr_port)
#define FDC_DATA    ((uint16_t)(fdc_msr_port + 1u))
#define FDC_MOTOR   0xFA7Eu

/*  Move the controller to the Vortex pair (1) or back to the Amstrad one (0).
 *  Hands the loan back first, so no responder is left answering the old
 *  address. Refused (stays Vortex) in the 664/6128 build. */
void fdc_set_vortex(int on);
int  fdc_vortex(void);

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

/*  ---- the image, in PSRAM -------------------------------------------
 *
 *  A .dsk goes in PSRAM rather than flash for two reasons. Flash is where the
 *  card executes from, and an erase parks both cores for tens of
 *  milliseconds while the CPC is fetching instructions out of us -- the rule
 *  the whole deferred-commit machinery exists for. And a disc is written to:
 *  AMSDOS saves a file by rewriting sectors, so an image in flash would mean
 *  an erase cycle per save, which is both slow and a wear problem no floppy
 *  has.
 *
 *  PSRAM contents SURVIVE A WARM RESET -- the chip is not power-cycled when
 *  the RP2350 reboots -- so an image uploaded once stays put across a
 *  reflash. That is worth a great deal when reflashing is how every
 *  measurement is taken, so the store carries a header and is revalidated at
 *  boot rather than assumed either way. */

/*  Where an uploader writes, and how much room there is. NULL if the board
 *  has no PSRAM, in which case there is nowhere to put a disc. */
uint8_t *fdc_image_buffer(uint32_t *cap);

/*  Make the bytes just written the disc in the drive. Returns non-zero if
 *  dsk.c recognised them. */
int  fdc_image_commit(uint32_t len);

/*  One line for the console: what is in the drive, and whether it came from
 *  this session or survived a reflash. */
const char *fdc_image_status(void);

/*  For the flash disc library: what it needs to know about the drive. */
uint32_t       fdc_write_gen(void);     /* +1 per write command completed  */
int            fdc_motor_on(void);      /* the CPC's motor line, as written */
uint32_t       fdc_image_gen(void);     /* +1 per disc put in the drive    */
uint32_t       fdc_image_len(void);     /* 0 = the drive is empty          */
const uint8_t *fdc_image_data(void);
int            fdc_image_busy(void);    /* mid-command, or a write in flight */
void           fdc_image_eject(void);

/*  ---- answering reads ------------------------------------------------
 *
 *  GO. A switch at all, rather than always on, because &FB7E and &FB7F are the
 *  real disc interface's ports -- the flash disc library remembers it and
 *  defaults it on, for a machine with the interface taken out. With a DDI-1 fitted, two cards would drive
 *  D0-D7 on the same read cycle, through nothing but the 100 ohm series
 *  resistors. So this is switched on deliberately, once the interface is out.
 *
 *  Answering takes two read responders from the speech path -- see
 *  cpc_bus_fdc_lend() -- and since 2026-11-04 only while the CPC is using the
 *  drive: its first access to &FB7E/&FB7F/&FA7E claims them, its next access
 *  to &FBFE or &FAEE hands them back between commands. fdc_reads_on() is GO;
 *  fdc_answering() is whether the loan is out right now. */
void fdc_reads(int on);
void fdc_claim(void);       /* take the responders now, not at the first access */
int  fdc_reads_on(void);
int  fdc_answering(void);
void fdc_isr_port_seen(uint16_t addr);  /* the bus watcher's interrupt, SRAM */

/*  Is there a byte for the data register, and what is it? The bus layer's
 *  lookahead asks these to keep the responder's FIFO stocked. Separate
 *  because "nothing to hand over" is a normal answer -- in a command phase
 *  the controller is listening, not talking. */
int     fdc_data_ready(void);
uint8_t fdc_next_byte(void);
/*  The rest of the sector or of the answer, handed to the bus layer's DMA
 *  stream in one go (cpc_bus_fdc_stream). 1 if it went, 0 if there is none
 *  or the stream cannot take it -- then fdc_next_byte() as before. */
int     fdc_stream_next(void);

/*  Called once a pass: keeps the status responder current and the data
 *  responder stocked. */
void fdc_tick(void);

/*  Called from the bus watcher's interrupt the moment a read of the data
 *  register is seen, so the status in front of the responder is right before
 *  the CPC's next access.
 *
 *  Parados tests CB about 4 us after taking a byte -- inside one main-loop
 *  pass -- so a status refreshed only by fdc_tick() is always one byte out of
 *  date at exactly the moment that matters. This is the same trick
 *  prime_one() uses for the speech handshake, and for the same reason. */
void fdc_isr_after_data_read(void);
void fdc_isr_after_data_write(void);

/*  The status this card would be showing right now, after the staging
 *  substitution and the RQM gate. For sp0256/host/fdcsim's trace mode, which
 *  compares it against the value the REAL controller showed beside every
 *  access in a capture -- the one comparison that can say "we answer
 *  differently" rather than "something went wrong". */
uint8_t fdc_published_msr_for_test(void);

/*  Put a disc in the drive from a dsk_t the caller owns.
 *
 *  For sp0256/host/fdcsim, which drives this very file against a model of
 *  Parados so the read path can be debugged without the bench. The firmware
 *  gets its image from PSRAM through fdc_image_commit(); the harness has it
 *  in a malloc'd buffer already and only needs the controller pointed at it. */
void fdc_image_attach_for_test(dsk_t *disc);

/*  Offer an I/O write. Non-zero if the address was ours, so the bus dispatch
 *  can stop looking -- the same contract as playcity_bus_write(). */
int  fdc_bus_write(uint16_t addr, uint8_t data);

/*  &F8FF, the CPC's generic peripheral reset, which AMSDOS writes once at
 *  boot. A real controller is reset by it and so is this one. */
void fdc_bus_reset(void);

/*  A read of &FB7F that the CPC made and somebody ELSE answered.
 *
 *  This is what keeps the observation path honest. The controller's state
 *  advances on reads as well as writes -- a result byte is handed over and
 *  the phase moves on -- so watching only writes desynchronises at the first
 *  command that has a result phase. On the first live CAT that happened at
 *  SENSE INT: the real DDI's result bytes were read by Parados, our copy
 *  never had its taken, it sat in RESULT, and the 41 writes that followed
 *  were framed as parameters of a command that had already finished. Four
 *  commands recorded out of a whole directory read.
 *
 *  The write watcher already queues these, because its filter matches on
 *  address alone and &FB7F is in it -- the drain was simply dropping
 *  anything with /WR high. The DATA is not usable (the watcher samples at
 *  /IORQ time, before the answering card drives the bus) but the data is not
 *  what is needed: only the fact that a byte was taken. &FB7E is deliberately
 *  NOT watched -- reading the Main Status Register has no side effect, and
 *  there are 63,851 of those in a CAT against a 256-entry queue.  */
void fdc_bus_read_seen(uint16_t addr);

void fdc_enable(int on);

/*  What the console prints: writes seen, the phase the controller reached,
 *  and the last commands decoded by name. */
void fdc_report(void);

#endif
