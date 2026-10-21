/* Allophone queue and sample pump around the vendor SP0256 core.
   Shared by the host WAV renderer and the Pico firmware.
   LambdaSpeak 4, GPL-3.

   The core runs at the chip's native rate: with the usual 3.12 MHz crystal
   the SP0256 emits 3120000/2/156 = 10000 samples per second. */
#ifndef SP0256_SPEAK_H
#define SP0256_SPEAK_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define SP0256_SAMPLE_RATE 10000
#define SP0256_QUEUE_LEN   256

/*  How long /LRQ reads high after an ALD write, in microseconds. Shared with
    the bus layer, which arms a hardware alarm on it: the CPC's own follow-up
    read is 25 to 33 us behind the write, so the latch has to be seen full and
    then seen free, both without the main loop being involved. */
#define SP0256_ALD_LATCH_US 12u

void    sp0256_speak_init(void);
int     sp0256_speak_push(uint8_t allophone); /* 1 = queued, 0 = queue full   */
int     sp0256_speak_queued(void);            /* allophones still waiting     */
int     sp0256_speak_idle(void);              /* queue empty and chip halted  */
int16_t sp0256_speak_next_sample(void);       /* one sample; feeds ALD itself */

/* The chip's two status lines, which CPC software polls through &FBEE:
     LRQ  -- Load ReQuest: 1 when the ALD register can take another allophone.
     SBY  -- StandBy:      1 when the chip is idle (not speaking).
   The SSA-1 reports SBY in bit 7 and LRQ in bit 6; the DK'tronics reports
   them the other way round. Stage 2 maps these onto whichever it is. */
/* Tell the speech core an allophone was just written to ALD, so /LRQ reads
   high for the next few microseconds. The only caller is the bus write ISR,
   which runs from RAM against a 4 us budget -- so this is an inline store and
   takes the timestamp the caller already has, rather than being a call that
   would reach it through a veneer in flash. */
extern volatile uint32_t sp0256_ald_us;
extern volatile uint8_t  sp0256_ald_seen;
/*  An allophone has been written but has not reached the queue yet.
 *
 *  The write interrupt sees the write; the main loop is what moves it out of
 *  the watcher's ring into the allophone queue, and that was measured taking
 *  43 us. SBY is derived from the queue, so in between the chip reported
 *  itself idle -- and Roland in Space's third read, 25 us after its write,
 *  was handed bf where it wanted 00. The latch window covers the first 12 us
 *  of that gap; this covers the rest of it, however long the main loop takes.  */
extern volatile uint8_t  sp0256_ald_pending;

static inline void sp0256_speak_note_ald_at(uint32_t now_us)
{
    sp0256_ald_us      = now_us;
    sp0256_ald_seen    = 1u;
    sp0256_ald_pending = 1u;
}
/*  Hold the last of a sound after the chip halts, in milliseconds, so
    software that feeds one allophone at a time does not sound chopped up.
    An invention, not emulation: 0 is the real chip and is the default. */
void     sp0256_speak_set_hold_ms(unsigned ms);
unsigned sp0256_speak_hold_ms(void);

int sp0256_speak_lrq(void);
int sp0256_speak_lrq_nolatch(void);
/* The latch state, for the emulation modes, which do not use the queue. */
int sp0256_ald_latch_active(void);
int sp0256_ald_outstanding(void);
int sp0256_speak_sby(void);

#ifdef __cplusplus
}
#endif
#endif
