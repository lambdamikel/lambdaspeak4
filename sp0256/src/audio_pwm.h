/* 8-bit PWM DAC with a DMA-paced sample clock, for a PAM8403-style amp.
   LambdaSpeak 4, GPL-3. */
#ifndef AUDIO_PWM_H
#define AUDIO_PWM_H
#include <stdint.h>
#include <stdbool.h>

/* Starts PWM on `gpio` and a jitter-free `rate` Hz sample clock. */
void audio_pwm_init(unsigned gpio, uint32_t rate);

/* True when a buffer needs refilling. */
bool audio_pwm_needs_fill(void);

/* Fills the free buffer by calling `next()` for each sample.
   Call whenever audio_pwm_needs_fill() is true. */
void audio_pwm_fill(int16_t (*next)(void));

/* Amdrum needs the opposite arrangement. The original is a latch and a DAC
   hanging off the data bus: there is no sample clock, the CPC's write *is* the
   sample, at whatever rate its Z80 loop manages. So the DMA pacing is stopped
   and each write sets the PWM level directly. */
void audio_pwm_direct(bool on);
void audio_pwm_write(uint8_t level);

#endif
