/* The LED bar.  LambdaSpeak 4, GPL-3.
 *
 * Ten segments, because ten-segment bars are the easy ones to buy -- eight
 * is the awkward size -- and because ten happens to solve a real problem
 * that eight could only paper over.
 *
 * The bar is split. The bottom five are a level meter, the top five are the
 * mode, and both are on at once, so the mode stays readable in Amdrum and
 * LambdaDrum where the audio never stops. With eight shared segments the
 * meter took the bar on the first sample and the mode flashed past unread.
 *
 * This file and everything above the pins works in LOGICAL order:
 *
 *     bit  9 8 7 6 5   4 3 2 1 0
 *          └───────┘   └───────┘
 *            mode        meter
 *          EPS SPO AM DK SSA1
 *
 * The PHYSICAL order on the board is not the same. The bar is mounted
 * notch-left, and the display wants the mode group on the left reading EPS
 * first, so firmware/led_hw.c remaps logical bits to pins. Nothing in this
 * file or in ls4_leds.c knows or needs to know that -- see led_hw.c for the
 * pin picture and for the byte port's socket pins.
 *
 * The eight bottom segments double as a general-purpose output port, which
 * is LambdaSpeak FS's echo-byte mode (&C4) and LambdaSpeak 3's &F0: pull the
 * bar out of its DIL socket and put DuPont wires in. A byte therefore spans
 * segments 0-7 and covers three of the mode lights while it is up, which is
 * the one case where the split gives way.
 */
#ifndef LS4_LEDS_H
#define LS4_LEDS_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define LS4_LED_SEGMENTS 10
#define LS4_LED_METER_SEGMENTS 5   /* bits 0-4 */
#define LS4_LED_MODE_SHIFT 5       /* bits 5-9 */

void     ls4_leds_byte(uint8_t b);       /* &F0, and echo-byte mode      */
void     ls4_leds_echo(int on);          /* &C4 in and out               */
void     ls4_leds_mode(uint8_t pattern); /* five mode bits, see leds.txt */
void     ls4_leds_level(int16_t sample); /* fed from the mixer           */
void     ls4_leds_disc(int on, uint8_t b);/* the drive's bytes, 0-7      */
uint16_t ls4_leds_get(void);             /* what the ten lines show      */
void     ls4_leds_tick(void);            /* decays the meter             */

/* Overridden by the firmware to drive the pins; the host harness just
   watches the value. */
void     ls4_leds_write(uint16_t b);
/* Power-up sweep across the bar. Blocking, about 1.5 s. */
void     ls4_leds_startup(void);

#ifdef __cplusplus
}
#endif
#endif
