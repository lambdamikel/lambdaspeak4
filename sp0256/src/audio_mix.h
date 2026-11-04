/* The one audio path: DECtalk, SP0256, LambdaDrum and Amdrum into a single
   PWM output.
   LambdaSpeak 4, GPL-3.

   LambdaSpeak 3 needed a summing op-amp and a ten-way DIP switch because its
   sources were separate analogue signals. Here they are all digital and in the
   same chip, so they are summed in software and leave on one pin. */
#ifndef AUDIO_MIX_H
#define AUDIO_MIX_H
#include <stdint.h>
#include <stdbool.h>

/* Twice DECtalk's native 11025 Hz.

   The obvious choice is 11025 -- it leaves the quality-critical speech
   untouched and every other source is slower. It is wrong for LambdaDrum:
   a kit is recorded at 16 kHz, so half its bandwidth is above an 11025 Hz
   Nyquist, and sample playback folds that band back down rather than losing
   it quietly. LambdaSpeak 3 had no such limit, because its PCM loop drove
   the PWM at the sample's own rate; running a 16 kHz kit through an
   11025 Hz mixer would have been a step backwards from a 2018 board.

   At 22050 a 16 kHz kit fits whole, and DECtalk upsamples by exactly two,
   which is the cheapest ratio there is. */
#define AUDIO_MIX_RATE   22050
#define DECTALK_NATIVE_RATE 11025

void audio_mix_init(unsigned gpio);

/* Called from the main loop whenever a buffer needs refilling: mixes every
   active source into it. */
bool audio_mix_needs_fill(void);
void audio_mix_fill(void);

/* DECtalk, pushed from core 1. Blocks while the ring is full, which is what
   paces the synthesiser. */
void audio_mix_push_dectalk(const int16_t *samples, int n);
void audio_mix_flush_dectalk(void);     /* drop what is queued, on stop */
/* The SP0256 playback rate, which follows the crystal the emulated card
   used: 10000 for the usual 3.12 MHz part, 12820 for DK'tronics' 4 MHz. */
void audio_mix_set_sp0256_hz(unsigned hz);
void audio_mix_probe(void);             /* what each source is producing */
/* The boot duet: arm before queuing the song, then read its clock. */
void    audio_mix_duet_arm(void);
int32_t audio_mix_duet_ms(void);     /* ms of DECtalk since its onset, or -1 */
void    audio_mix_duet_end(void);
int  audio_mix_dectalk_space(void);     /* room now; ask before pushing
                                           from core 0, which must not block */

/* Amdrum bypasses the mixer: the CPC's write is the sample, so the level goes
   straight to the PWM and the sample clock stops. */
void audio_mix_direct(bool on);

/*  Our channel's half of the PWM compare register, published so the bus
    write ISR can set the Amdrum duty without a cross-unit call. Null until
    audio_mix_init() has run. */
extern volatile uint16_t *audio_mix_cc16;
void audio_mix_write(uint8_t level);
#endif
