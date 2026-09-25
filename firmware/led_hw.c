/* The LED bar's eight pins.  LambdaSpeak 4, GPL-3.
 *
 * Ten segments, consecutive from GP35, so the whole bar is one masked write.
 * In a DIL socket the bottom eight are a general-purpose output port, which
 * is what LambdaSpeak FS's echo-byte mode (&C4) exposes.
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

void ls4_leds_write(uint16_t b)
{
    gpio_put_masked64(LED_MASK, (uint64_t)b << LED0_PIN);
}
