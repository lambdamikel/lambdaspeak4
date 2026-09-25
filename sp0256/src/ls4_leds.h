/* The LED bar.  LambdaSpeak 4, GPL-3.
 *
 * Eight segments in a DIL socket, which is LambdaSpeak FS's arrangement and
 * the good one: pull the bar out, put DuPont wires in, and the same eight
 * lines are a general-purpose output port for the CPC.
 *
 * Four things want the bar, in descending priority:
 *
 *   1. echo-byte mode (&C4) -- the CPC owns it outright
 *   2. a byte sent with &F0 -- until something else claims it
 *   3. a level meter, while sample audio is playing
 *   4. the current mode, otherwise
 *
 * LambdaSpeak FS had to offer an Amdrum mode with the meter turned off,
 * because running it cost PCM quality on an ATmega sampling the data bus in
 * a tight loop. That trade does not exist here -- the mixer already has the
 * sample in hand, so the meter is a comparison and a shift -- so there is no
 * option to turn it off and no control byte spent on one.
 */
#ifndef LS4_LEDS_H
#define LS4_LEDS_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    LS4_LED_MODE = 0,   /* showing what mode the card is in      */
    LS4_LED_BYTE,       /* showing a byte from &F0               */
    LS4_LED_ECHO,       /* echo-byte mode: the CPC owns the port */
    LS4_LED_LEVEL       /* bar-graph meter on the audio          */
} ls4_led_src_t;

void    ls4_leds_byte(uint8_t b);       /* &F0, and echo-byte mode      */
void    ls4_leds_echo(int on);          /* &C4 in and out               */
void    ls4_leds_mode(uint8_t pattern); /* five mode bits, see leds.txt */
void    ls4_leds_level(int16_t sample); /* fed from the mixer           */
uint8_t ls4_leds_get(void);             /* what the eight lines show    */
void    ls4_leds_tick(void);            /* decays the meter             */

/* Overridden by the firmware to drive the pins; the host harness just
   watches the value. */
void    ls4_leds_write(uint8_t b);

#ifdef __cplusplus
}
#endif
#endif
