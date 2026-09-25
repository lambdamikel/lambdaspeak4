/* The LED bar. LambdaSpeak 4, GPL-3. */
#include "ls4_leds.h"

static ls4_led_src_t src;
static uint8_t       byte_val, mode_val, level_val;
static uint8_t       peak;          /* decays, so the meter is readable */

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
    mode_val = pattern;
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
    if (src != LS4_LED_ECHO) src = LS4_LED_LEVEL;
    refresh();
}

/* Called at a human rate, not an audio one: without a decay the bar would
   latch at whatever the loudest moment was and never come down. */
void ls4_leds_tick(void)
{
    if (peak) peak--;
}

uint8_t ls4_leds_get(void)
{
    return src == LS4_LED_LEVEL ? level_val
         : src == LS4_LED_MODE  ? mode_val : byte_val;
}
