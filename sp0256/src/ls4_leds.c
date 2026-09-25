/* The LED bar. LambdaSpeak 4, GPL-3. */
#include "ls4_leds.h"

static ls4_led_src_t src;
static uint8_t       byte_val, mode_val, level_val;
static uint8_t       peak;          /* decays, so the meter is readable */

/* Ticks during which the meter may not take the bar. Without it the mode
   would be unreadable in exactly the modes you most want to check: Amdrum
   and LambdaDrum stream audio continuously, so the meter would claim the
   bar on the first sample and never give it back. Changing mode therefore
   holds the pattern for a moment first, and the meter resumes after. */
#define MODE_HOLD_TICKS 45u         /* about 1.5 s at the 30 Hz tick */
static uint8_t mode_hold;

__attribute__((weak)) void ls4_leds_write(uint8_t b) { (void)b; }

/* The meter is fed from the audio path -- per buffer from the mixer, and per
   CPC write in Amdrum mode, which is tens of thousands of times a second. So
   the pins are only touched when the pattern actually changes. */
static void refresh(void)
{
    static int     have_last;
    static uint8_t last;
    uint8_t v = src == LS4_LED_ECHO  ? byte_val
              : src == LS4_LED_BYTE  ? byte_val
              : src == LS4_LED_LEVEL ? level_val
                                     : mode_val;
    if (have_last && v == last) return;
    last = v; have_last = 1;
    ls4_leds_write(v);
}

/* &F0 and echo-byte both land here. A byte put up with &F0 stays up: it was
   asked for explicitly, and the CPC may be using the bar as an output port
   rather than as a display. The next mode change releases it. */
void ls4_leds_byte(uint8_t b)
{
    byte_val = b;
    if (src != LS4_LED_ECHO) src = LS4_LED_BYTE;
    refresh();
}

void ls4_leds_echo(int on)
{
    src = on ? LS4_LED_ECHO : LS4_LED_MODE;
    refresh();
}

void ls4_leds_mode(uint8_t pattern)
{
    mode_val  = pattern;
    mode_hold = MODE_HOLD_TICKS;
    if (src != LS4_LED_ECHO) src = LS4_LED_MODE;
    refresh();
}

/* A bar graph, not a bit pattern: n lit segments for the current peak. The
   thresholds are roughly 6 dB apart, so the meter behaves like an ear rather
   than like a linear scale -- eight linear steps would sit dark until the
   signal was almost clipping. */
void ls4_leds_level(int16_t sample)
{
    uint16_t mag = (uint16_t)(sample < 0 ? -(int32_t)sample : sample);
    uint8_t  n   = 0;

    if (mag > 256)   n = 1;
    if (mag > 724)   n = 2;
    if (mag > 1448)  n = 3;
    if (mag > 2896)  n = 4;
    if (mag > 5793)  n = 5;
    if (mag > 11585) n = 6;
    if (mag > 16384) n = 7;
    if (mag > 23170) n = 8;

    if (n > peak) peak = n;
    if (!peak) { if (src == LS4_LED_LEVEL) { src = LS4_LED_MODE; refresh(); } return; }

    level_val = (uint8_t)((1u << peak) - 1u);
    /* Echo-byte mode owns the bar outright, a byte from &F0 keeps it until
       the mode changes, and a just-changed mode keeps it for a moment. */
    if (src == LS4_LED_ECHO || src == LS4_LED_BYTE || mode_hold) return;
    src = LS4_LED_LEVEL;
    refresh();
}

/* Called at a human rate, not an audio one: without a decay the bar would
   latch at whatever the loudest moment was and never come down. */
void ls4_leds_tick(void)
{
    if (peak) peak--;
    if (mode_hold) {
        if (--mode_hold == 0 && src == LS4_LED_MODE) refresh();
    }
}

uint8_t ls4_leds_get(void)
{
    return src == LS4_LED_LEVEL ? level_val
         : src == LS4_LED_MODE  ? mode_val : byte_val;
}
