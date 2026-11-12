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
#define ACT_PIN  45                       /* D4 READ and D5 WRITE, together */

void led_hw_init(void)
{
    for (unsigned i = 0; i < LS4_LED_SEGMENTS; i++) {
        gpio_init(LED0_PIN + i);
        gpio_set_dir(LED0_PIN + i, GPIO_OUT);
        /* 4 mA is the reset default and more than the 470 ohm cathode
           networks (RN1/RN2) let a segment draw. Explicit so nobody raises it:
           the bar is deliberately not on 8 or 12 mA. VOH is only guaranteed to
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

/* The power-up sweep: a bright cell running the length of the bar and back,
 * with a dimmer cell either side of it. It says "this board is alive and its
 * ten segments all work" before anything else has had a chance to report,
 * and it is the only thing that does -- the mode display looks identical
 * whether the firmware just started or has been sitting there for an hour.
 *
 * The bar has no PWM behind it, so brightness is three sub-frames of plain
 * on-and-off: a segment at level 3 is lit for all three, level 1 for one.
 * Fast enough that the eye integrates it rather than seeing a flicker.
 *
 * This writes the pins directly rather than going through ls4_leds_write,
 * because that takes the logical bit order and remaps it, and here the
 * physical order is the whole point. GP39 will look brighter than its
 * neighbours: the Core2350B's own LED is in parallel with that segment. */
void ls4_leds_startup(void)
{
    static const int SUB = 3, STEP_MS = 22;
    uint8_t level[LS4_LED_SEGMENTS];

    /* D4 and D5 join in, following the direction of travel: green going out,
     * yellow coming back. They are anti-parallel on GP45 -- low lights READ,
     * high lights WRITE, hi-Z is dark -- so the sweep exercises both of them
     * and all ten bar segments in one go, which is every indicator the board
     * has. See docs/leds.md. */
    gpio_init(ACT_PIN);
    gpio_disable_pulls(ACT_PIN);

    for (int pass = 0; pass < 2; ++pass) {
        for (int n = 0; n < 2 * (LS4_LED_SEGMENTS - 1); ++n) {
            const int fwd = n < LS4_LED_SEGMENTS - 1;
            const int pos = fwd ? n : 2 * (LS4_LED_SEGMENTS - 1) - n;

            gpio_put(ACT_PIN, fwd ? 0 : 1);
            gpio_set_dir(ACT_PIN, GPIO_OUT);

            for (int i = 0; i < LS4_LED_SEGMENTS; ++i) {
                const int d = i > pos ? i - pos : pos - i;
                level[i] = d == 0 ? 3u : d == 1 ? 1u : 0u;
            }
            for (int sub = 0; sub < SUB; ++sub) {
                uint16_t pins = 0;
                for (int i = 0; i < LS4_LED_SEGMENTS; ++i)
                    if (level[i] > (uint8_t)sub) pins |= 1u << i;
                gpio_put_masked64(LED_MASK, (uint64_t)pins << LED0_PIN);
                sleep_ms(STEP_MS / SUB);
            }
        }
    }
    gpio_put_masked64(LED_MASK, 0);
    gpio_set_dir(ACT_PIN, GPIO_IN);      /* hi-Z: both activity LEDs dark */
}
