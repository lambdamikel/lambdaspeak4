/* LambdaSpeak 4 -- "is the module alive?"  GPL-3.
 *
 * The first thing to run on a half-built board, and deliberately the thing
 * with the fewest prerequisites on it: no DECtalk, no CPC, no passives, no
 * LEDs. Stages 0 and 1 of docs/board.md need nothing on the card at all
 * beyond a way of getting USB to the module.
 *
 * WHAT IT WILL NOT TOUCH
 *
 * Only GP35..GP45 are ever driven -- the ten LED-bar segments and the two
 * activity LEDs. Nothing else is safe on a part-built board:
 *
 *   GP0..GP26   go to U1..U4, the '245 buffers. With no CPC attached and
 *               DIR (GP27) floating, a buffer may well be driving toward the
 *               Pico; driving back into it is a contention, through 100 ohm
 *               at best on D0-D7 and through nothing at all on the rest.
 *   GP46        /RSET, into U4 -- same reason.
 *   GP47        tied to BOOTSEL through R11 on the Core2350B. Driving it is
 *               how you reset into the bootloader by accident.
 *
 * so this file drives none of them, and says so out loud at start-up.
 */

#include <stdio.h>
#include "pico/stdlib.h"
#include "pico/unique_id.h"
#include "hardware/structs/sysinfo.h"
#include "hardware/clocks.h"

#define LED0_PIN  35                  /* the bar, GP35..GP44 */
#define LED_N     10
#define ACT_PIN   45                  /* D4 READ and D5 WRITE, both on this */

/* The bar's labels, in the order the segments physically sit once the
 * remapping in led_hw.c is applied -- see docs/leds.md. Printed beside each
 * step so the console and the board can be read against each other. */
static const char *const seg_name[LED_N] = {
    "EPS", "SPO", "AM", "DK", "SSA1",
    "meter 1", "meter 2", "meter 3", "meter 4", "meter 5"
};

static void banner(void)
{
    const uint32_t id  = sysinfo_hw->chip_id;
    const uint32_t pkg = sysinfo_hw->package_sel & 1u;

    pico_unique_board_id_t uid;
    pico_get_unique_board_id(&uid);

    puts("");
    puts("LambdaSpeak 4 -- smoke test");
    puts("===========================");

    /* The package bit is the honest A/B test. The bring-up note used to say
     * that toggling GP44 and GP45 proves a B variant; it does not. RP2350A
     * and RP2350B are the same die in different packages, so the pad logic
     * for GP30..GP47 answers on both and a read-back follows what you wrote
     * whether or not the pin is bonded out. SYSINFO.PACKAGE_SEL is the chip
     * telling you which package it is in, and an LED is the other honest
     * test, because a pin that is not bonded cannot light one. */
    printf("package    : %s  (PACKAGE_SEL=%u)\n",
           pkg == 0u ? "QFN80 -- RP2350B, 48 GPIO" :
                       "QFN60 -- RP2350A, 30 GPIO  <-- WRONG PART FOR THIS BOARD",
           pkg);
    printf("chip id    : 0x%08lx  (part 0x%04lx, revision %lu)\n",
           (unsigned long)id,
           (unsigned long)((id >> 12) & 0xffffu),
           (unsigned long)(id >> 28));
    printf("board id   : ");
    for (unsigned i = 0; i < PICO_UNIQUE_BOARD_ID_SIZE_BYTES; ++i) {
        printf("%02x", uid.id[i]);
    }
    puts("");
    printf("GPIO built : %d\n", NUM_BANK0_GPIOS);
    printf("sys clock  : %lu Hz\n", (unsigned long)clock_get_hz(clk_sys));
    puts("");
    puts("driving GP35..GP45 only -- the bus pins, /RSET and GP47 are left");
    puts("alone, see the note at the top of smoke.c");
    puts("");
    puts("  nothing lighting up?  that is expected until the resistors are in:");
    puts("    D4/D5 (GP45) need R35 and R36");
    puts("    the bar (GP35-44) needs RN1 and RN2, and DS1 in its socket");
    puts("");
    puts("keys:  b bar walk   a activity   l all on   o all off");
    puts("       p identify sweep   s stop/go   i info");
    puts("       1-9,0 toggle GP35..GP44   x toggle GP45   (steady)");
    puts("       q hold GP35-39   w hold GP40-44");
    puts("");
}

static void leds_init(void)
{
    for (int i = 0; i < LED_N; ++i) {
        gpio_init(LED0_PIN + i);
        gpio_set_dir(LED0_PIN + i, GPIO_OUT);
        gpio_set_drive_strength(LED0_PIN + i, GPIO_DRIVE_STRENGTH_4MA);
        gpio_put(LED0_PIN + i, 0);
    }
    gpio_init(ACT_PIN);
    gpio_set_dir(ACT_PIN, GPIO_OUT);
    gpio_set_drive_strength(ACT_PIN, GPIO_DRIVE_STRENGTH_4MA);
    gpio_put(ACT_PIN, 0);
}

static void all_bar(bool on)
{
    for (int i = 0; i < LED_N; ++i) {
        gpio_put(LED0_PIN + i, on);
    }
}

static void walk_bar(void)
{
    puts("bar: one segment at a time, left to right as the silkscreen reads");
    for (int i = 0; i < LED_N; ++i) {
        all_bar(false);
        gpio_put(LED0_PIN + i, 1);
        printf("  GP%-2d  segment %2d  %s\n", LED0_PIN + i, i + 1, seg_name[i]);
        sleep_ms(400);
    }
    all_bar(false);
    puts("  if that ran right to left, DS1 is in its socket backwards");
}

/* One pin at a time, slowly, naming each as it goes: the way to find out
 * which GPIO an LED nobody documented is actually on. The Core2350B carries
 * an LED of its own that is not in core2350b_pins.py, and it follows this
 * firmware -- so it is on one of the pins below, in parallel with whatever
 * the card puts there. */
static void identify(void)
{
    puts("identify: 2 s per pin, GP35..GP45 -- say which one lights");
    all_bar(false);
    gpio_put(ACT_PIN, 0);
    for (int pin = LED0_PIN; pin <= ACT_PIN; ++pin) {
        gpio_put(pin, 1);
        printf("  GP%-2d  on\n", pin);
        sleep_ms(2000);
        gpio_put(pin, 0);
    }
    puts("identify: done, all off");
}

static void blink_activity(void)
{
    puts("activity: D4 (READ) and D5 (WRITE), both on GP45");
    for (int i = 0; i < 6; ++i) {
        gpio_put(ACT_PIN, i & 1);
        sleep_ms(200);
    }
    gpio_put(ACT_PIN, 0);
}

int main(void)
{
    stdio_init_all();
    leds_init();

    /* Two seconds for a terminal to attach, but never a wait that blocks:
     * the LEDs have to do something whether or not anyone is watching USB. */
    const absolute_time_t until = make_timeout_time_ms(2000);
    while (!stdio_usb_connected() && !time_reached(until)) {
        tight_loop_contents();
    }
    banner();

    bool running = true;
    uint32_t beat = 0;
    for (;;) {
        const int c = getchar_timeout_us(0);
        switch (c) {
        case 'b': walk_bar();                 break;
        case 'a': blink_activity();           break;
        case 'l': all_bar(true);
                  gpio_put(ACT_PIN, 1);
                  puts("all on");             break;
        case 'o': all_bar(false);
                  gpio_put(ACT_PIN, 0);
                  puts("all off");            break;
        case 'i': banner();                   break;
        case 'p': identify(); running = false;
                  puts("stopped after identify");  break;
        /* Hold ONE pin, steady, until told otherwise. A sweep is no good for
         * finding an undocumented LED, because whoever is watching the board
         * cannot read the console at the same time; this takes the timing out
         * of it entirely. 1-9 and 0 are GP35..GP44, x is GP45. */
        /* Halves, so an unknown pin can be bisected instead of walked. */
        case 'q': case 'w': {
            const int lo = (c == 'q') ? LED0_PIN : LED0_PIN + 5;
            running = false;
            all_bar(false);
            gpio_put(ACT_PIN, 0);
            for (int i = 0; i < 5; ++i) gpio_put(lo + i, 1);
            printf("holding GP%d..GP%d high, everything else low\n", lo, lo + 4);
            break;
        }
        case '1': case '2': case '3': case '4': case '5':
        case '6': case '7': case '8': case '9': case '0':
        case 'x': {
            const int pin = (c == 'x') ? ACT_PIN
                          : (c == '0') ? LED0_PIN + 9
                                       : LED0_PIN + (c - '1');
            /* Toggle, not exclusive-hold: bisecting an unknown pin needs
             * arbitrary combinations, and 'o' clears them all again. */
            running = false;
            gpio_put(pin, !gpio_get_out_level(pin));
            printf("GP%d %s\n", pin, gpio_get_out_level(pin) ? "ON" : "off");
            break;
        }
        case 's': running = !running;
                  puts(running ? "running" : "stopped"); break;
        default:  break;
        }

        if (running) {
            blink_activity();
            walk_bar();
            printf("alive -- %lu\n", (unsigned long)++beat);
        } else {
            sleep_ms(50);
        }
    }
}
