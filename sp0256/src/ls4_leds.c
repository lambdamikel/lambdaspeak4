/* The LED bar. LambdaSpeak 4, GPL-3. */
#include "ls4_leds.h"

static uint8_t  byte_val;       /* &F0 / echo-byte: spans segments 0-7     */
static uint8_t  mode_val;       /* five bits, shown on segments 5-9        */
static uint8_t  meter_val;      /* bar graph, segments 0-4                 */
static uint8_t  peak;           /* decays, so the meter reads as a meter   */
static uint8_t  showing_byte;   /* a byte is up, from &F0 or echo-byte     */
static uint8_t  echo;           /* echo-byte mode: the CPC owns the port   */
static uint8_t  disc_val;       /* a byte passing to or from the disc      */
static uint8_t  showing_disc;   /* the drive is transferring               */

__attribute__((weak)) void ls4_leds_write(uint16_t b) { (void)b; }

/* The meter is fed from the audio path -- per buffer from the mixer, and per
   CPC write in Amdrum mode, tens of thousands of times a second -- so the
   pins are only touched when the pattern actually changes. */
static void refresh(void)
{
    static int      have_last;
    static uint16_t last;
    uint16_t v;

    if (showing_byte) {
        /* A byte covers segments 0-7, so the two top mode lights survive
           and the other three are lent out for the duration. */
        v = (uint16_t)byte_val | ((uint16_t)(mode_val & 0x18u) << LS4_LED_MODE_SHIFT);
    } else if (showing_disc && !echo) {
        /* The disc's bytes, the same way. Below &F0 and echo mode and never
           in echo mode at all: there the bar is the CPC's output port, and
           a sector going past must not drive whatever is wired to it. */
        v = (uint16_t)disc_val | ((uint16_t)(mode_val & 0x18u) << LS4_LED_MODE_SHIFT);
    } else {
        v = (uint16_t)meter_val
          | ((uint16_t)(mode_val & 0x1Fu) << LS4_LED_MODE_SHIFT);
    }

    if (have_last && v == last) return;
    last = v; have_last = 1;
    ls4_leds_write(v);
}

void ls4_leds_byte(uint8_t b)
{
    byte_val     = b;
    showing_byte = 1;
    refresh();
}

void ls4_leds_echo(int on)
{
    echo = on ? 1u : 0u;
    if (!on) showing_byte = 0;
    refresh();
}

void ls4_leds_mode(uint8_t pattern)
{
    mode_val = pattern;
    /* Selecting a mode takes the bar back from a byte put up with &F0. Echo
       mode keeps it, because there the CPC owns the port outright. */
    if (!echo) showing_byte = 0;
    refresh();
}

/* A bar graph over five segments rather than eight, with thresholds about
   7 dB apart: a 35 dB window, which is what a level meter wants. Linear
   steps would sit dark until the signal was nearly clipping. */
void ls4_leds_level(int16_t sample)
{
    uint16_t mag = (uint16_t)(sample < 0 ? -(int32_t)sample : sample);
    uint8_t  n   = 0;

    if (mag > 600)   n = 1;
    if (mag > 1800)  n = 2;
    if (mag > 5000)  n = 3;
    if (mag > 13000) n = 4;
    if (mag > 26000) n = 5;

    if (n > peak) peak = n;
    meter_val = (uint8_t)((1u << peak) - 1u);
    refresh();
}

/* Called at a human rate, not an audio one: without a decay the bar would
   latch at whatever the loudest moment was and never come down. */
void ls4_leds_tick(void)
{
    if (!peak) return;
    peak--;
    meter_val = (uint8_t)((1u << peak) - 1u);
    refresh();
}

/*  The drive is transferring: show b, or with on == 0 give the bar back. */
void ls4_leds_disc(int on, uint8_t b)
{
    showing_disc = on ? 1u : 0u;
    disc_val     = b;
    refresh();
}

uint16_t ls4_leds_get(void)
{
    if (showing_byte)
        return (uint16_t)byte_val | ((uint16_t)(mode_val & 0x18u) << LS4_LED_MODE_SHIFT);
    if (showing_disc && !echo)
        return (uint16_t)disc_val | ((uint16_t)(mode_val & 0x18u) << LS4_LED_MODE_SHIFT);
    return (uint16_t)meter_val | ((uint16_t)(mode_val & 0x1Fu) << LS4_LED_MODE_SHIFT);
}
