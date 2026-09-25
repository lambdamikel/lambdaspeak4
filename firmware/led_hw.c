/* The LED bar's eight pins.  LambdaSpeak 4, GPL-3.
 *
 * Consecutive from GP35, so the whole bar is one masked write rather than
 * eight. In a DIL socket the same eight lines are a general-purpose output
 * port, which is what LambdaSpeak FS's echo-byte mode (&C4) exposes.
 */
#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "ls4_leds.h"

#define LED0_PIN 35
#define LED_MASK (0xFFu << LED0_PIN)

void led_hw_init(void)
{
    for (unsigned i = 0; i < 8; i++) {
        gpio_init(LED0_PIN + i);
        gpio_set_dir(LED0_PIN + i, GPIO_OUT);
    }
}

void ls4_leds_write(uint8_t b)
{
    gpio_put_masked64((uint64_t)LED_MASK, (uint64_t)b << LED0_PIN);
}
