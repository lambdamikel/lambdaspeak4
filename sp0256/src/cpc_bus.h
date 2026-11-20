/* CPC expansion-bus interface. LambdaSpeak 4, GPL-3. */
#ifndef CPC_BUS_H
#define CPC_BUS_H
#include <stdbool.h>
#include <stdint.h>

/* Pin assignment -- must stay consecutive; see cpc_bus.pio. */
#define CPC_D0_PIN    0     /* .. GP7  */
#define CPC_A0_PIN    8     /* .. GP23 */
#define CPC_IORQ_PIN  24
#define CPC_RD_PIN    25
#define CPC_WR_PIN    26
#define CPC_DIR_PIN   27

void cpc_bus_init(void);
void cpc_bus_poll(void);              /* drain writes, refresh the status byte */
void cpc_bus_act_tick(void);          /* clears the GP45 activity LED */
void cpc_bus_disc_act(bool write);   /* the drive light: D4 READ, D5 WRITE */
uint64_t cpc_bus_sram_irqs(void);     /* may run while flash is being written */
uint32_t cpc_bus_idle_ms(void);       /* since the CPC last touched us */
void cpc_bus_debug(void);             /* what the PIO can actually see */
uint32_t cpc_bus_writes(void);        /* counter, for the console */
void cpc_bus_ald_test(void);          /* replay the SSA-1 handshake here */
void cpc_bus_trace_clear(void);       /* re-arm the speech-port trace   */
extern volatile uint32_t cpc_bus_isr_runs, cpc_bus_polls;   /* for hangrec.c */
/*  ---- lending two read responders to the disc controller -------------
 *
 *  There is no spare state machine. pio0 holds rom_read and three
 *  cpc_io_read instances, and every responder has to live in pio0 because
 *  they all drive D0-D7 and DIR, and a GPIO has exactly one owner -- which is
 *  why the free state machines in pio1 are no use for this.
 *
 *  docs/disc-emulation.md specifies a page responder that would serve a whole
 *  &FBxx page from one machine and leave room. It is also a rework of the one
 *  path on this card where every fault so far has lived. So first, the cheap
 *  thing: the two responders the speech path can spare are RE-POINTED.
 *  &FAEE (the SSA-1 mirror) becomes &FB7E, and &FBFE (the DK'tronics port)
 *  becomes &FB7F. Y holds the address a machine answers for and is loaded at
 *  init with pio_sm_exec; it can be loaded again.
 *
 *  **The cost is explicit:** while they are lent, the mirror and DK'tronics
 *  ports do not answer. That is the right trade for finding out whether a
 *  FIFO-fed responder can keep up with 63,851 status polls, because that is
 *  the assumption the page responder would be built on.  */
void cpc_bus_fdc_lend(int on);
int  cpc_bus_fdc_lent(void);
/* The loan given back from the bus interrupt; see cpc_bus.c. */
void cpc_bus_fdc_return_now(void);

/*  The Main Status Register the status responder should be handing out. Fills
 *  its FIFO, so four reads can be answered between passes -- safe because the
 *  MSR does not change within a phase, and every call drops the stale copies
 *  first. */
void cpc_bus_fdc_msr(uint8_t msr);
/*  Both lent FIFOs emptied in place, the loan kept (the controller's reset). */
void cpc_bus_fdc_clear_fifos(void);
/*  The data responder's staged bytes thrown away, the reads it reported kept:
 *  for an answer the CPU gave up on (fdc.c, fdc_bus_write()). */
void cpc_bus_fdc_drop_data(void);
/*  Whether the speech mode answers this lendable port (&FAEE in SSA-1, &FBFE
    in DK'tronics) -- only then does an access take the loan back. */
int  cpc_bus_speech_needs(uint16_t addr);

/*  Up to four of the bytes the data register will hand over next, in order.
 *  A FIFO is a lookahead, not a cache: the data register serves successive
 *  bytes, so queueing the next four is exactly right and buys 40 us of slack
 *  against a CPC that polls between them. */
void cpc_bus_fdc_fill_data(void);

/*  Reads the lent machines answered, and how many came out of an empty FIFO
 *  -- a starved read serves the port's low byte, or &00 on the Vortex pair
 *  (repoint() in cpc_bus.c), so this is the number that says whether a FIFO-fed
 *  responder can keep up with a polling CPC. */
void cpc_bus_fdc_counts(uint32_t *msr_reads, uint32_t *msr_starved,
                        uint32_t *data_reads, uint32_t *data_starved);

/*  How many bytes are actually sitting in front of the data responder. This
 *  is the ground truth for RQM -- the bit means "a byte is in the register,
 *  come and get it", and nothing else is entitled to claim it. */
unsigned cpc_bus_fdc_data_level(void);

/*  A run of bytes for the data register -- the rest of a sector, the rest of
 *  an answer -- fed into its FIFO by DMA, behind whatever is queued; up to
 *  512. 0 when it cannot be (no loan, a run still going out): the caller
 *  stages bytes as before. data_level() counts the run's unwritten bytes. */
int  cpc_bus_fdc_stream(const uint8_t *src, unsigned n);
int  cpc_bus_fdc_streaming(void);

#endif
