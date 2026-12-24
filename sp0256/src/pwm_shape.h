/* The last step of the audio path: a 16-bit sample becomes PWM duties.
   LambdaSpeak 4, GPL-3.

   Until 2026-12-23 a sample was cut to 8 bits and one duty was written per
   sample, from a DMA timer that knew nothing of the PWM. Two noises came of
   it. The cut: about 32 dB of signal to noise at -20 dBFS and 11 at -40. And
   the clocks: a sample lasted 26.57 PWM periods, so each took effect up to
   1.7 us late, by a different amount every time.

   Now a sample is PWM_SUBS duties, each held for a whole number of periods,
   and what a duty cannot express is carried into the next ones (second-order
   error feedback), which moves the rounding noise up to where R1/C1 and the
   ear are not. The pulses are centred (phase-correct PWM): with one edge
   fixed, a loud 3 kHz tone distorted at -46 dB. Simulated from the exact
   pulse edges, 30 Hz - 10.5 kHz, signal to noise and distortion in dB:

                     440 Hz -3   3 kHz -3   440 Hz -20   440 Hz -40
       before             47.9       39.0         31.8         11.5
       now                75.3       66.0         58.7         39.5

   No Pico headers here, so host/pwm_shape_test.c tests this very code. */
#ifndef PWM_SHAPE_H
#define PWM_SHAPE_H
#include <stdint.h>

#define PWM_LEVELS  126     /* duty 0-126; a centred period is 2 x 126 = 252 clocks */
#define PWM_SUBS    9       /* duties a sample ... */
#define PWM_HOLD    3       /* ... each for this many periods: 27 in all */
#define PWM_MID     (PWM_LEVELS / 2)
/*  Two steps short of the rails (-0.3 dB). The feedback moves a duty by -1 to
 *  +2 steps, so with this it can never clip, and needs no clamp to say so. */
#define PWM_SWING   (PWM_MID - 2)

typedef struct { uint32_t e1, e2; } pwm_shape_t;    /* the last two remainders, Q16 */

/*  v is -32768..32767; out gets PWM_SUBS duties. */
static inline __attribute__((always_inline))
void pwm_shape(pwm_shape_t *s, int32_t v, uint16_t *out)
{
    const uint32_t base = (uint32_t)((PWM_MID << 16) + v * (2 * PWM_SWING));
    /*  Silence is one constant duty and nothing else. Without this the
     *  remainders of the last sound would go round for ever as a faint hiss. */
    uint32_t e1 = v ? s->e1 : 0u, e2 = v ? s->e2 : 0u;
    for (int i = 0; i < PWM_SUBS; i++) {
        const uint32_t t = base + 2u * e1 - e2;
        out[i] = (uint16_t)(t >> 16);
        e2 = e1;
        e1 = t & 0xFFFFu;
    }
    s->e1 = e1;
    s->e2 = e2;
}
#endif
