/* The LED bar's ten pins.  LambdaSpeak 4, GPL-3.
 *
 * Ten segments, consecutive from GP35, so the whole bar is one masked write.
 * In a DIL socket the bottom eight are a general-purpose output port, which
 * is what LambdaSpeak FS's echo-byte mode (&C4) exposes.
 *
 * THE LOGICAL ORDER IS REMAPPED ON THE WAY TO THE PINS, and this file is the
 * only place that knows it. ls4_leds.c, the mode table, the meter and the
 * host harness all keep the logical order: bits 0-4 meter, bits 5-9 mode.
 *
 * Why: the bar is mounted notch-left, because every other socketed part on
 * this board has its notch left and consistency there is what prevents
 * putting one in backwards. That fixes GP35 at the left-hand end. But the
 * display wants MODE on the left, and wants it reading in the same direction
 * as the pattern table in docs/leds.md -- so the mode bits are reversed as
 * well as moved:
 *
 *     GP35 GP36 GP37 GP38 GP39   GP40 GP41 GP42 GP43 GP44
 *     EPS  SPO  AM   DK   SSA1    L0   L1   L2   L3   L4
 *     |<-------- MODE -------->| |<------- LEVEL ------->|
 *    notch                                      louder ->
 *
 * Read the five left-hand lights left to right and you have the five-bit
 * code exactly as docs/leds.md writes it. The meter grows away from the
 * mode group, which is the conventional direction.
 *
 * It also happens to put the eight byte-port bits on eight CONTIGUOUS socket
 * pins, 3 to 10, where the plain half-swap would have split them across
 * 1-3 and 6-10. See the pin table in docs/leds.md.
 */
#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "ls4_leds.h"

#define LED0_PIN 35
/* 64-bit: the bar starts at GP35, so a 32-bit shift would be undefined. */
#define LED_MASK (0x3FFull << LED0_PIN)   /* ten segments, GP35..GP44 */

void led_hw_init(void)
{
    for (unsigned i = 0; i < LS4_LED_SEGMENTS; i++) {
        gpio_init(LED0_PIN + i);
        gpio_set_dir(LED0_PIN + i, GPIO_OUT);
        /* 4 mA is the reset default and more than the 330 ohm series
           resistors draw. Explicit so nobody raises it: the bar is
           deliberately not on 8 or 12 mA. Note VOH is only guaranteed to
           2.62 V at 3.3 V, so a pin is really 3.3 V behind about 170 ohm --
           which is why a blue bar (Vf ~3.2 V) will not light here. */
        gpio_set_drive_strength(LED0_PIN + i, GPIO_DRIVE_STRENGTH_4MA);
    }
}

/* Mode bits 9..5 -> GP35..GP39 (reversed, so the bar reads EPS first);
   meter bits 0..4 -> GP40..GP44 (in order, so it grows rightwards). */
static inline uint16_t led_to_pins(uint16_t b)
{
    return (uint16_t)(  ((b >> 9) & 1u)
                     | (((b >> 8) & 1u) << 1)
                     | (((b >> 7) & 1u) << 2)
                     | (((b >> 6) & 1u) << 3)
                     | (((b >> 5) & 1u) << 4)
                     |  ((b & 0x1Fu)   << 5));
}

void ls4_leds_write(uint16_t b)
{
    gpio_put_masked64(LED_MASK, (uint64_t)led_to_pins(b) << LED0_PIN);
}
