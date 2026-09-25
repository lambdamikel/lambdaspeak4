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

/* DECtalk's native rate, so the quality-critical source is never resampled.
   The SP0256's 10 kHz is resampled up to meet it. */
#define AUDIO_MIX_RATE 11025

void audio_mix_init(unsigned gpio);

/* Called from the main loop whenever a buffer needs refilling: mixes every
   active source into it. */
bool audio_mix_needs_fill(void);
void audio_mix_fill(void);

/* DECtalk, pushed from core 1. Blocks while the ring is full, which is what
   paces the synthesiser. */
void audio_mix_push_dectalk(const int16_t *samples, int n);
void audio_mix_flush_dectalk(void);     /* drop what is queued, on stop */

/* Amdrum bypasses the mixer: the CPC's write is the sample, so the level goes
   straight to the PWM and the sample clock stops. */
void audio_mix_direct(bool on);
void audio_mix_write(uint8_t level);
#endif
