/*  AY-3-8910 / YMZ294 programmable sound generator.  GPL-3.
 *
 *  PlayCity is two of these, left and right, giving the six extra channels.
 *  docs/playcity.md has the port map and the audit; this is the chip.
 *
 *  Three tone channels, one noise source and one envelope generator each.
 *  The YMZ294 is an AY without the two I/O ports, so registers 14 and 15 are
 *  simply absent -- which is why nothing here has a port register.
 *
 *  **The clock is not fixed, and that is the part that bites.** A PlayCity
 *  comes up at 2 MHz and sounds like an Atari ST; software that wants CPC
 *  pitch writes an index to the CTC to divide it down to 1 MHz. Get that
 *  wrong and every tune plays in the wrong key, so the clock is a parameter
 *  here rather than a constant.
 *
 *  Sample generation adds a filtered edge (psg_blep.h) at the exact tick the
 *  chip's output steps. Until 2026-12-23 each sample was the chip's average
 *  over that sample, which leaves a square wave's overtones above 11 kHz only
 *  19-31 dB down, folded back as notes that belong to no key. Mike heard it
 *  as noise when all six channels play.
 */
#ifndef PSG_H
#define PSG_H

#include <stdint.h>

/*  The mixer's per-sample path belongs in RAM, not in flash.
 *
 *  Everything audio_mix_fill() calls runs 22050 times a second through the
 *  XIP cache, and that cache is small enough that a few hundred bytes of
 *  code movement changes which lines alias. Measured on the card: the same
 *  idle loop read 9.88 us a pass in one build and 15.3 us in the next, with
 *  no change to the code the idle path executes -- only its address. A
 *  5 us swing is not a detail here, because the number to stay under is the
 *  10.25 us the CPC's fastest read loop comes round in.
 *
 *  Pinning these functions in SRAM takes the variable out. Guarded because
 *  psg.c and playcity.c also build for the host tests, where there is no
 *  such thing as flash. */
#include "ls4_hot.h"

#define PSG_REGS 14                 /* 0-13; the YMZ has no I/O ports */

typedef struct {
    uint8_t  reg[PSG_REGS];
    uint8_t  latched;               /* which register a write will land in */

    /*  Tone, noise and envelope all run off one tick, the chip clock over
     *  eight. Tone toggles when its counter reaches the period, which gives
     *  f = clock / (16 * period) -- the formula the CPC's own note table
     *  uses, where middle C is period 239. */
    uint32_t tone_cnt[3];
    uint8_t  tone_out[3];
    uint32_t noise_cnt;
    uint32_t noise_lfsr;
    uint8_t  noise_out;
    uint32_t env_cnt;
    uint8_t  env_step;              /* 0-31 within the shape               */
    uint8_t  env_hold;
    uint8_t  env_level;             /* 0-31, where a held envelope rests    */

    uint32_t clock_hz;              /* 2 000 000 at reset, 1 000 000 on CPC */
    uint32_t out_hz;
    uint32_t tick_acc;              /* fixed point, ticks owed this sample */
    uint32_t per_sample;            /* ticks a sample, 16.16 */
    uint32_t to_phase;              /* a time in ticks 16.16 -> a row of blep[], 0.32 */

    int32_t  level;                 /* what the chip puts out now            */
    int32_t  sum;                   /* the filtered output, Q15              */
    int32_t  tail[16];              /* edges still on their way, a ring      */
    uint8_t  head;
    uint8_t  dirty;                 /* a register changed since the last mix */
} psg_t;

void psg_reset(psg_t *p, uint32_t clock_hz, uint32_t out_hz);
void psg_set_clock(psg_t *p, uint32_t clock_hz);

/*  The two-port interface PlayCity exposes: one port latches a register
 *  number, the other writes it. */
void psg_select(psg_t *p, uint8_t reg);
void psg_write(psg_t *p, uint8_t value);

/*  One output sample, -32768..32767, the three channels summed. */
int16_t psg_sample(psg_t *p);

/*  The clock index PlayCity's CTC takes, as Arkos writes it: see the table
 *  in docs/playcity.md. Returns 0 for an index that selects nothing. */
uint32_t psg_clock_for_index(uint8_t index);

#endif
