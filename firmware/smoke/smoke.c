/* LambdaSpeak 4 -- "is the module alive?"  GPL-3.
 *
 * The first thing to run on a half-built board, and deliberately the thing
 * with the fewest prerequisites on it: no DECtalk, no CPC, no passives, no
 * LEDs. Stages 0 and 1 of docs/board.md need nothing on the card at all
 * beyond a way of getting USB to the module.
 *
 * WHAT IT WILL NOT TOUCH
 *
 * Driven: GP35..GP45 (the bar and the activity LEDs), GP32 (the audio PWM,
 * into a passive low-pass and U6 -- nothing to fight), GP27 held HIGH (DIR,
 * see bus_safe()), GP30/GP31 only on the MP3 and MIDI keys, and GP33/GP34
 * only on the clock keys, bit-banged open-drain (see the I2C note below).
 * Nothing else is safe on a part-built board:
 *
 *   GP0..GP26   go to U1..U4, the '245 buffers. A buffer may well be driving
 *               toward the Pico; driving back into it is a contention,
 *               through 100 ohm at best on D0-D7 and through nothing at all
 *               on the rest.
 *   GP46        /RSET, into U4 -- same reason.
 *               The joint check ('J') puts the chip's own weak pulls on
 *               these, about 50 uA, and reads; it drives nothing.
 *   GP47        the PSRAM chip select on the 2 MB and 8 MB modules: driving
 *               it fights the PSRAM. (Not linked to BOOTSEL, as once said.)
 *
 * so this file drives none of them, and says so out loud at start-up.
 */

#include <stdio.h>
#include "pico/stdlib.h"
#include "pico/unique_id.h"
#include "hardware/structs/sysinfo.h"
#include "hardware/clocks.h"
#include "hardware/pwm.h"
#include "hardware/uart.h"
#include "hardware/flash.h"
#include "hardware/psram.h"
#include "hardware/sync.h"
#include "hardware/structs/pads_bank0.h"

#define LED0_PIN  35                  /* the bar, GP35..GP44 */
#define LED_N     10
#define ACT_PIN   45                  /* D4 READ and D5 WRITE, both on this */

/* The audio generator, for step 2b. Deliberately the same shape the real
 * firmware presents to the board -- audio_mix.c sets wrap 255 and idles the
 * channel at 128, so the filter sees the same ~586 kHz carrier and the same
 * 1.65 V mid-rail here as it will in service. Anything that works for this
 * test works for speech.
 *
 * Why this exists at all: it needs only the Pico SDK, and in the firmware
 * speech only ever starts from a CPC write. Without this, the analog path --
 * filter, U6's buffers, C3, the trimmers, SW2's poles and the two output
 * jacks -- could not be tested until a CPC was attached, which is exactly
 * the staging docs/board.md's step 2b exists to avoid. */
#define AUDIO_PIN   32
#define AUDIO_WRAP  255               /* 8-bit, as audio_mix.c does */
#define AUDIO_MID   128               /* idle level = 1.65 V at the filter */
#define AUDIO_RATE  22050             /* AUDIO_MIX_RATE, so the band matches */

static uint audio_slice, audio_chan;

/* A quarter-LSB-centred sine, +-127, so a full-scale tone spans the whole
 * 8-bit range the DMA would. Generated rather than computed at run time:
 * 256 bytes of flash against pulling in sinf. */
static const signed char sine256[256] = {
       2,    5,    8,   11,   14,   17,   20,   23,   26,   29,   32,   35,   38,   41,   44,   47,
      50,   53,   56,   58,   61,   64,   67,   69,   72,   74,   77,   79,   82,   84,   86,   89,
      91,   93,   95,   97,   99,  101,  103,  105,  106,  108,  110,  111,  113,  114,  115,  117,
     118,  119,  120,  121,  122,  123,  124,  124,  125,  125,  126,  126,  127,  127,  127,  127,
     127,  127,  127,  127,  126,  126,  125,  125,  124,  124,  123,  122,  121,  120,  119,  118,
     117,  115,  114,  113,  111,  110,  108,  106,  105,  103,  101,   99,   97,   95,   93,   91,
      89,   86,   84,   82,   79,   77,   74,   72,   69,   67,   64,   61,   58,   56,   53,   50,
      47,   44,   41,   38,   35,   32,   29,   26,   23,   20,   17,   14,   11,    8,    5,    2,
      -2,   -5,   -8,  -11,  -14,  -17,  -20,  -23,  -26,  -29,  -32,  -35,  -38,  -41,  -44,  -47,
     -50,  -53,  -56,  -58,  -61,  -64,  -67,  -69,  -72,  -74,  -77,  -79,  -82,  -84,  -86,  -89,
     -91,  -93,  -95,  -97,  -99, -101, -103, -105, -106, -108, -110, -111, -113, -114, -115, -117,
    -118, -119, -120, -121, -122, -123, -124, -124, -125, -125, -126, -126, -127, -127, -127, -127,
    -127, -127, -127, -127, -126, -126, -125, -125, -124, -124, -123, -122, -121, -120, -119, -118,
    -117, -115, -114, -113, -111, -110, -108, -106, -105, -103, -101,  -99,  -97,  -95,  -93,  -91,
     -89,  -86,  -84,  -82,  -79,  -77,  -74,  -72,  -69,  -67,  -64,  -61,  -58,  -56,  -53,  -50,
     -47,  -44,  -41,  -38,  -35,  -32,  -29,  -26,  -23,  -20,  -17,  -14,  -11,   -8,   -5,   -2,
};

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
    puts("driving GP35..GP45, GP32 (audio) and GP27 (bus DIR, held HIGH so");
    puts("the card does not fight the CPC) -- the rest of the bus pins,");
    puts("/RSET and GP47 are left alone, see the note at the top of smoke.c");
    printf("bus DIR   : GP27 = %d  (1 = CPC drives us, which is the safe one)\n",
           gpio_get_out_level(27));
    puts("");
    puts("  nothing lighting up?  that is expected until the resistors are in:");
    puts("    D4/D5 (GP45) need R35 and R36");
    puts("    the bar (GP35-44) needs RN1 and RN2, and DS1 in its socket");
    puts("");
    puts("keys:  b bar walk   a activity   l all on   o all off");
    puts("       p identify sweep   s stop/go   i info");
    puts("       1-9,0 toggle GP35..GP44   x toggle GP45   (steady)");
    puts("       q hold GP35-39   w hold GP40-44");
    puts("audio (GP32, step 2b):");
    puts("       t 1 kHz for 3 s   v 1 kHz held until a key");
    puts("       g stepped sweep 100 Hz - 10 kHz   m park at mid-scale");
    puts("");
    puts("  no sound?  U6 must be in its socket -- OR LK1/LK2 fitted and the");
    puts("  socket empty. Both together shorts an op-amp output to the filter.");
    puts("mp3 / serial (GP30/GP31, step 6):");
    puts("       y probe the YX5300   j play track 1   n stop");
    puts("       r shuffle all   e next   f previous   h pause   > resume");
    puts("       + louder   - quieter   u listen on GP31 for 5 s");
    puts("  this module never answers: it obeys and says nothing. See the");
    puts("  note above mp3_cmd -- do not wait on an acknowledgement.");
    puts("midi (GP30/GP31 at 31250, step 6b):");
    puts("       z play a scale out of J7   Z listen on J6 for 10 s");
    puts("       L loop: one cable from J7 to J6");
    puts("board:");
    puts("       J solder joints, module to bus chips   I flash and PSRAM");
    puts("clock (GP33/GP34, step 6c):");
    puts("       c scan the I2C bus   d read the DS3231");
    puts("       k set it -- send 'k' then 7 BCD bytes, ss mm hh dow dd mo yy");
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

/* ---- the serial port, and the YX5300 MP3 module on J4 -------------------
 *
 * GP30 is TX and GP31 is RX, shared between J4 (the MP3 module), J2 (an
 * FTDI cable) and the MIDI pair. This drives it at 9600 for the MP3 module.
 *
 * THE TRAP: gpio_set_function(30, GPIO_FUNC_UART) does NOT give a UART
 * here. On RP2350 these pins carry the UART on the AUX function:
 *
 *     funcsel 2   GP30 = UART0 CTS,  GP31 = UART0 RTS
 *     funcsel 11  GP30 = UART0 TX,   GP31 = UART0 RX     <- this one
 *
 * so it must be GPIO_FUNC_UART_AUX. Ask for the obvious one and the port
 * comes up on the flow-control pins instead and nothing is ever sent, with
 * no error anywhere -- the same silent failure as the I2C blocks below,
 * from the same cause: these are high-numbered pins whose function map is
 * not the one GP0..GP29 taught you to expect.
 *
 * The module runs from +5 V and its TX comes back through the R21/R22
 * divider, 6k8 over 10k, which puts 5 V down to 2.98 V at GP31. Our TX goes
 * out at 3.3 V, which a YX5300 reads as a high perfectly well. */
#define MP3_UART   uart0
#define MP3_TX_PIN 30
#define MP3_RX_PIN 31
#define MP3_BAUD   9600

static void mp3_init(void)
{
    uart_init(MP3_UART, MP3_BAUD);
    gpio_set_function(MP3_TX_PIN, GPIO_FUNC_UART_AUX);
    gpio_set_function(MP3_RX_PIN, GPIO_FUNC_UART_AUX);
    uart_set_format(MP3_UART, 8, 1, UART_PARITY_NONE);
    uart_set_fifo_enabled(MP3_UART, true);
}

/* 7E FF 06 CMD FB DH DL EF -- the short frame, without the two optional
 * checksum bytes, which every YX5300 and clone accepts.
 *
 * FB is the feedback flag. It is 01 here, "acknowledge this", which is the
 * correct thing to ask for -- but on the module fitted to this board it
 * changes nothing. Tried both ways on 2026-10-16: it obeys every command
 * perfectly and never sends a single byte back, not to a command with
 * feedback requested, nor to 0x48, 0x42 or 0x4b, which are queries and
 * should answer regardless.
 *
 * So this clone's TX pin is decorative. That looked exactly like a dead
 * receive path for most of an hour, and was nothing of the kind: playing a
 * track is what proved the link had been working the whole time. Anything
 * built on top of this must not wait for an acknowledgement -- which, as it
 * happens, is already true of the firmware, because &F1 serial mode is a
 * transparent pipe and the CPC owns the conversation. */
static void mp3_cmd(uint8_t cmd, uint8_t dh, uint8_t dl)
{
    const uint8_t f[8] = { 0x7e, 0xff, 0x06, cmd, 0x01, dh, dl, 0xef };
    uart_write_blocking(MP3_UART, f, sizeof f);
}

static const char *mp3_what(uint8_t c)
{
    switch (c) {
    case 0x3a: return "card inserted";
    case 0x3b: return "card removed";
    case 0x3d: return "track finished";
    case 0x3f: return "online, device mask";
    case 0x40: return "ERROR returned by the module";
    case 0x41: return "ack";
    case 0x42: return "status";
    case 0x48: return "file count on the card";
    case 0x4b: return "current track";
    default:   return "";
    }
}

/* Dumps whatever arrives for `ms`, decoding any complete 7E..EF frames.
 * Used on its own as a bare serial monitor -- it is the only way to see
 * what is on GP31 without a scope, and it will serve MIDI in later. */
static int mp3_listen(unsigned ms)
{
    uint8_t f[16], raw[64];
    unsigned n = 0, frames = 0, nraw = 0, total = 0, errs = 0;
    const absolute_time_t until = make_timeout_time_ms(ms);
    while (!time_reached(until)) {
        /* Frame and overrun errors are read separately. A module answering
           at the wrong baud shows up here as noise rather than as nothing,
           and that is a completely different diagnosis. */
        errs |= uart_get_hw(MP3_UART)->rsr & 0xfu;
        uart_get_hw(MP3_UART)->rsr = 0;
        if (!uart_is_readable(MP3_UART)) { tight_loop_contents(); continue; }
        const uint8_t b = uart_getc(MP3_UART);
        ++total;
        if (nraw < sizeof raw) raw[nraw++] = b;
        if (b == 0x7e) n = 0;
        if (n < sizeof f) f[n++] = b;
        if (b != 0xef || n < 8) continue;
        printf("  <-");
        for (unsigned i = 0; i < n; ++i) printf(" %02x", f[i]);
        printf("   %s", mp3_what(f[3]));
        if (f[3] == 0x48 || f[3] == 0x4b) printf(" = %u", (f[5] << 8) | f[6]);
        puts("");
        ++frames; n = 0;
    }
    /* The point of this: "no frame parsed" and "no byte arrived" are
       different results, and reporting the first as the second is how you
       end up blaming a module that was answering all along. */
    if (total && !frames) {
        printf("  %u byte%s arrived but no 7e..ef frame:", total,
               total == 1 ? "" : "s");
        for (unsigned i = 0; i < nraw; ++i) printf(" %02x", raw[i]);
        puts(total > nraw ? " ..." : "");
    }
    if (errs) {
        printf("  UART errors: %s%s%s%s-- the line is active but the bits\n",
               (errs & 1u) ? "framing " : "", (errs & 2u) ? "parity " : "",
               (errs & 4u) ? "break "   : "", (errs & 8u) ? "overrun " : "");
        puts("  are not being read as 9600 8N1. Suspect the baud rate.");
    }
    return (int)frames;
}

/* Is anything out there at all, before a single byte is sent?
 *
 * R22 is 10k from GP31 to ground, so with nothing plugged into J4 that pin
 * is pulled low and stays low. A powered YX5300 idles its TX high, which
 * arrives through the R21/R22 divider as 2.98 V. So the resting level of
 * GP31 separates "no module, no power, or TX not connected" from "module is
 * there and we have not been understood" -- which are completely different
 * problems, and guessing between them wastes an afternoon. */
static void mp3_line_check(void)
{
    gpio_set_function(MP3_RX_PIN, GPIO_FUNC_SIO);
    gpio_set_dir(MP3_RX_PIN, GPIO_IN);
    gpio_disable_pulls(MP3_RX_PIN);      /* R22 is the only pull that counts */
    busy_wait_us(200);
    const bool high = gpio_get(MP3_RX_PIN);
    printf("  GP31 idles %s -- %s\n",
           high ? "HIGH" : "LOW",
           high ? "a powered module is holding its TX up, good"
                : "nothing is driving it; R22 is winning");
    if (!high) {
        puts("    so before anything else: is J4 pin 3 at +5 V, is the");
        puts("    module the right way round (its silkscreen reads RX TX VCC");
        puts("    GND against our TX RX VCC GND, so pin 1 to pin 1), and is");
        puts("    its own power LED lit?");
    }
}

static void mp3_probe(void)
{
    puts("mp3: 9600 on GP30/GP31, UART_AUX -- talking to the YX5300");
    mp3_line_check();
    mp3_init();
    /* Prove the function select took. Asking for GPIO_FUNC_UART here would
       quietly land on CTS/RTS and send nothing; 11 is the one that works. */
    printf("  GP30 funcsel %d, GP31 funcsel %d (want 11, UART_AUX)\n",
           gpio_get_function(MP3_TX_PIN), gpio_get_function(MP3_RX_PIN));
    while (uart_is_readable(MP3_UART)) (void)uart_getc(MP3_UART);

    puts("  reset (0x0c)");
    mp3_cmd(0x0c, 0, 0);
    mp3_listen(1500);
    puts("  select the TF card (0x09)");
    mp3_cmd(0x09, 0, 0x02);
    mp3_listen(700);
    puts("  how many files? (0x48)");
    mp3_cmd(0x48, 0, 0);
    int got = mp3_listen(1200);

    if (got == 0) {
        /* A cardless module may still answer a status query with a 0x40
           error frame. Any frame at all proves our TX reaches its RX, which
           is the half of the link the idle-level check cannot see. */
        puts("  nothing yet -- asking for status (0x42), since even an error");
        puts("  frame would prove our TX is getting through");
        mp3_cmd(0x42, 0, 0);
        got += mp3_listen(1200);
        mp3_cmd(0x4b, 0, 0);
        got += mp3_listen(1200);
    }

    if (got == 0) {
        puts("  silence.");
        puts("  If GP31 idled HIGH above, the module is powered and its TX");
        puts("  is wired: start with the SD card. A YX5300 with no card is");
        puts("  mute -- not just to 0x48, but to 0x42 and 0x4b as well, which");
        puts("  was measured on 2026-10-16 rather than assumed. Put a card");
        puts("  in with an mp3 on it and run this again.");
        puts("  If GP31 idled LOW, it is power or the connector, not the card.");
        puts("  And if a card is in and it is still mute, meter J4 pin 1: our");
        puts("  TX idles at 3.3 V, and 0 V there means the fault is our side.");
    }
}

/* ---- MIDI, on the same UART at 31250 ------------------------------------
 *
 * One UART shared four ways: J2 as a breakout, J4 for the MP3 module, and
 * the two DIN sockets. GP30 and GP31 land on all of them in parallel, so
 * sending MIDI also squirts 31250-baud data at the MP3 module's RX, which
 * is expecting 9600. Harmless -- it sees framing noise and ignores it --
 * but worth knowing before the module does something unexpected.
 *
 * Out needs only R14 and R15. The loop runs from +3.3 V rather than the
 * classic +5 V, and that is deliberate: (3.3 - 1.2) / 440 is about 4.8 mA,
 * where the 5 V circuit everyone copies delivers 8.6 mA against a
 * specification that asks for 5.
 *
 * In goes through OK1, so it needs the optocoupler, R19, D2 and R20. */
#define MIDI_BAUD 31250

static void midi_init(void)
{
    uart_init(MP3_UART, MIDI_BAUD);
    gpio_set_function(MP3_TX_PIN, GPIO_FUNC_UART_AUX);
    gpio_set_function(MP3_RX_PIN, GPIO_FUNC_UART_AUX);
    uart_set_format(MP3_UART, 8, 1, UART_PARITY_NONE);
    uart_set_fifo_enabled(MP3_UART, true);
}

static void midi_note(uint8_t note, uint8_t vel, bool on)
{
    const uint8_t m[3] = { (uint8_t)(on ? 0x90 : 0x80), note, vel };
    uart_write_blocking(MP3_UART, m, sizeof m);
}

static void midi_out_test(void)
{
    /* C major up and back, channel 1. Long enough that each note reads as a
     * note rather than a click. If the synth stays silent, check it is on
     * channel 1 and that its local control has not been left off. */
    static const uint8_t scale[] = {
        60, 62, 64, 65, 67, 69, 71, 72, 71, 69, 67, 65, 64, 62, 60
    };
    puts("midi out: C major on channel 1, out of J7 at 31250");
    puts("  the MP3 module shares GP30 and will see this as noise at 9600.");
    puts("  Harmless, but do not be surprised if it reacts.");
    midi_init();
    for (unsigned i = 0; i < count_of(scale); ++i) {
        midi_note(scale[i], 100, true);
        sleep_ms(180);
        midi_note(scale[i], 0, false);
        sleep_ms(20);
    }
    puts("midi out: done");
}

static void midi_in_test(unsigned ms)
{
    static const char *const kind[8] = {
        "note off", "note on", "aftertouch", "control change",
        "program change", "channel pressure", "pitch bend", "system"
    };
    printf("midi in: listening on J6 for %u s -- play something\n", ms / 1000u);
    midi_init();
    while (uart_is_readable(MP3_UART)) (void)uart_getc(MP3_UART);

    unsigned total = 0, shown = 0, rt = 0;
    uint8_t st = 0, d[2];
    unsigned nd = 0, want = 0;
    const absolute_time_t until = make_timeout_time_ms(ms);
    while (!time_reached(until)) {
        if (!uart_is_readable(MP3_UART)) { tight_loop_contents(); continue; }
        const uint8_t b = uart_getc(MP3_UART);
        ++total;
        /* Clock and active sensing, which a synth emits constantly and which
           would bury everything worth seeing. Counted, not printed. */
        if (b >= 0xf8) { ++rt; continue; }
        if (b & 0x80u) {
            st = b; nd = 0;
            const uint8_t hi = b & 0xf0u;
            want = (hi == 0xc0u || hi == 0xd0u) ? 1u : 2u;
            continue;
        }
        if (!st) continue;              /* data before any status: ignore */
        d[nd++] = b;
        if (nd < want) continue;
        nd = 0;
        if (shown >= 40) continue;      /* a held chord can run away */
        printf("  %-16s ch %2u  %3u", kind[(st >> 4) & 7u],
               (st & 0x0fu) + 1u, d[0]);
        if (want == 2) printf("  %3u", d[1]);
        puts("");
        ++shown;
    }
    /* Active sensing and clock are the proof the opto works even when
       nobody touched a key, so say so rather than reporting a bare byte
       count that reads like a failure. */
    if (rt && !shown) {
        printf("  %u bytes, all of them realtime (active sensing or clock).\n", rt);
        puts("  That is the synth idling -- and it means the whole receive");
        puts("  path works: R19, OK1's LED, D2, the 6N137 and R20 all pass.");
        puts("  Press 'Z' again and play a key while it listens.");
        return;
    }
    if (total == 0) {
        puts("  nothing arrived.");
        puts("  J6 pins 4 and 5 are the easiest thing on this board to get");
        puts("  backwards, and OK1 must be in its socket the right way round.");
        puts("  D2 goes cathode toward OK1 pin 2. Check the synth is really");
        puts("  sending on its MIDI OUT and not its THRU.");
    } else {
        printf("  %u bytes in total, %u of them realtime%s\n", total, rt,
               shown >= 40 ? ", display capped at 40 messages" : "");
    }
}

/* ---- I2C, bit-banged, for the DS3231 on J5 ------------------------------
 *
 * It has to be bit-banged, and that is a property of the board rather than
 * a preference. J5 is wired SDA to GP33 and SCL to GP34, and the RP2350
 * offers I2C on those two pins as:
 *
 *     GP32  I2C0 SDA      GP33  I2C0 SCL
 *     GP34  I2C1 SDA      GP35  I2C1 SCL
 *
 * -- so the two roles are exactly inverted from what the card needs, and the
 * pins belong to different I2C instances regardless. Neither block can drive
 * this pair. The two pairs that would work are both spoken for: GP32 is
 * AUDIO and GP35 is LED0.
 *
 * None of which matters for a DS3231. It is a 100 kHz part with no timing
 * subtleties, and the ZS-042 module carries its own pull-ups to VCC, which
 * is why J5 pin 3 is +3.3 V and not +5 V.
 *
 * GP33 and GP34 are outside the rule at the top of this file, and safely so:
 * they go to J3 and J5 and nowhere else, so there is no second driver on
 * either net. Both are driven open-drain -- pulled low, released high --
 * which is what I2C requires and also what makes a wiring error harmless. */
#define SDA_PIN 33
#define SCL_PIN 34
#define I2C_T   5                     /* us per half bit, so about 100 kHz */

static void sda_lo(void) { gpio_set_dir(SDA_PIN, GPIO_OUT); }
static void sda_hi(void) { gpio_set_dir(SDA_PIN, GPIO_IN);  }
static void scl_lo(void) { gpio_set_dir(SCL_PIN, GPIO_OUT); }
static bool sda_get(void) { return gpio_get(SDA_PIN); }

/* Releases SCL and waits for it to actually rise, which is how a slave
 * stretches the clock. The timeout stops a missing module hanging the test. */
static bool scl_hi(void)
{
    gpio_set_dir(SCL_PIN, GPIO_IN);
    for (int i = 0; i < 1000; ++i) {
        if (gpio_get(SCL_PIN)) return true;
        busy_wait_us(1);
    }
    return false;
}

static void i2c_bb_init(void)
{
    /* The output register stays 0 for both pins forever: open-drain here is
     * direction, not level. Driving a hard high would fight the pull-ups. */
    gpio_init(SDA_PIN); gpio_put(SDA_PIN, 0); gpio_set_dir(SDA_PIN, GPIO_IN);
    gpio_init(SCL_PIN); gpio_put(SCL_PIN, 0); gpio_set_dir(SCL_PIN, GPIO_IN);
    gpio_pull_up(SDA_PIN);            /* belt and braces: the module has its
                                         own, but this keeps the bus defined
                                         when nothing is plugged into J5 */
    gpio_pull_up(SCL_PIN);
}

static void i2c_start(void)
{
    sda_hi(); scl_hi(); busy_wait_us(I2C_T);
    sda_lo(); busy_wait_us(I2C_T);
    scl_lo(); busy_wait_us(I2C_T);
}

static void i2c_stop(void)
{
    sda_lo(); busy_wait_us(I2C_T);
    scl_hi(); busy_wait_us(I2C_T);
    sda_hi(); busy_wait_us(I2C_T);
}

/* Returns true when the slave acknowledged. */
static bool i2c_tx(uint8_t v)
{
    for (int i = 0; i < 8; ++i) {
        if (v & 0x80u) sda_hi(); else sda_lo();
        v = (uint8_t)(v << 1);
        busy_wait_us(I2C_T);
        if (!scl_hi()) return false;
        busy_wait_us(I2C_T);
        scl_lo(); busy_wait_us(I2C_T);
    }
    sda_hi(); busy_wait_us(I2C_T);
    if (!scl_hi()) return false;
    busy_wait_us(I2C_T);
    const bool ack = !sda_get();
    scl_lo(); busy_wait_us(I2C_T);
    return ack;
}

static uint8_t i2c_rx(bool ack)
{
    uint8_t v = 0;
    sda_hi();
    for (int i = 0; i < 8; ++i) {
        busy_wait_us(I2C_T);
        if (!scl_hi()) return 0xff;
        busy_wait_us(I2C_T);
        v = (uint8_t)((v << 1) | (sda_get() ? 1u : 0u));
        scl_lo(); busy_wait_us(I2C_T);
    }
    if (ack) sda_lo(); else sda_hi();
    busy_wait_us(I2C_T);
    scl_hi(); busy_wait_us(I2C_T);
    scl_lo(); sda_hi(); busy_wait_us(I2C_T);
    return v;
}

static bool i2c_probe(uint8_t addr)
{
    i2c_start();
    const bool ack = i2c_tx((uint8_t)(addr << 1));   /* write */
    i2c_stop();
    return ack;
}

/* A ZS-042 answers twice: 0x68 is the DS3231 itself and 0x57 the AT24C32
 * EEPROM beside it. Seeing only one of them says the module is in but
 * something is off; seeing neither says the bus is dead. */
static void i2c_scan(void)
{
    puts("i2c: scanning 0x08..0x77 on GP33/GP34, bit-banged");
    int n = 0;
    for (uint8_t a = 0x08; a < 0x78; ++a) {
        if (!i2c_probe(a)) continue;
        const char *who = a == 0x68 ? "  <- DS3231, the clock"
                        : a == 0x57 ? "  <- AT24C32 EEPROM on the ZS-042"
                                    : "";
        printf("  0x%02x%s\n", a, who);
        ++n;
    }
    if (n == 0) {
        puts("  nothing answered.");
        puts("  SDA is GP33 = J5 pin 2, SCL is GP34 = J5 pin 1, and J5 is");
        puts("  SCL SDA VCC GND -- swapping the module is the usual cause.");
        puts("  J5 pin 3 must be +3.3 V, not +5 V: the module pulls the bus");
        puts("  up to its own VCC and GP33/GP34 are not 5 V tolerant.");
    } else {
        printf("  %d device%s\n", n, n == 1 ? "" : "s");
    }
}

#define DS3231 0x68

static bool ds3231_regs(uint8_t *r, unsigned n)
{
    i2c_start();
    if (!i2c_tx(DS3231 << 1) || !i2c_tx(0x00)) { i2c_stop(); return false; }
    i2c_start();
    if (!i2c_tx((DS3231 << 1) | 1u))           { i2c_stop(); return false; }
    for (unsigned i = 0; i < n; ++i) r[i] = i2c_rx(i + 1 < n);
    i2c_stop();
    return true;
}

static unsigned bcd(uint8_t v) { return (v >> 4) * 10u + (v & 0x0fu); }

static void ds3231_show(void)
{
    static const char *const dow[8] = {
        "?", "Monday", "Tuesday", "Wednesday", "Thursday",
        "Friday", "Saturday", "Sunday"
    };
    uint8_t r[7];
    if (!ds3231_regs(r, sizeof r)) {
        puts("clock: no answer at 0x68 -- run the scan with 'c' first");
        return;
    }
    /* Bit 6 of the hours register selects 12-hour mode. The part powers up
     * in 24-hour, and nothing here ever sets it, but read it rather than
     * assume: a module that has been in someone else's project might. */
    const unsigned hh = (r[2] & 0x40u)
        ? bcd(r[2] & 0x1fu) % 12u + ((r[2] & 0x20u) ? 12u : 0u)
        : bcd(r[2] & 0x3fu);
    printf("clock: %s 20%02u-%02u-%02u %02u:%02u:%02u\n",
           dow[r[3] & 7u], bcd(r[6]), bcd(r[5] & 0x1fu), bcd(r[4] & 0x3fu),
           hh, bcd(r[1] & 0x7fu), bcd(r[0] & 0x7fu));
}

/* The one bus pin this test must touch, and the reason is worth stating.
 *
 * GP27 is DIR on U1, the data '245, whose CE is tied to ground -- it is
 * always enabled, and direction is the only control. High is A to B, the
 * CPC driving us; LOW is us driving the CPC.
 *
 * The RP2350 brings its pads out of reset with the pull-DOWN enabled, so a
 * firmware that simply ignores GP27 leaves the card wired to drive the
 * Z80's data bus, for as long as it is powered. R27-R34 bound that to about
 * 50 mA a line so nothing burns, but the machine will not boot and the
 * fault looks like bad soldering.
 *
 * So this test drives it high and leaves it there. That makes the smoke
 * test safe to run with the card in a CPC, which it was not before. */
static void bus_safe(void)
{
    gpio_init(27);
    gpio_put(27, 1);
    gpio_set_dir(27, GPIO_OUT);
    gpio_pull_up(27);
}

/* ---- 'I': which flash and PSRAM the module carries -----------------------
 *
 * Two chip sets have shipped as "Core2350B, 8 MB", so a card's log has to
 * say which one it is. The SDK reads the PSRAM's ID at boot, before XIP is
 * set up; its weak hook is the way to keep the raw bytes. */
static volatile uint8_t ps_kgd, ps_eid;
static volatile bool    ps_answered;

size_t psram_eid_to_size(uint8_t kgd, uint8_t eid)
{
    ps_kgd = kgd; ps_eid = eid; ps_answered = true;
    if (kgd != 0x5du) return 0;
    switch (eid >> 5) {
    case 0:         return 2u << 20;
    case 1:         return 4u << 20;
    case 2: case 3: return 8u << 20;
    case 4:         return 16u << 20;
    default:        return eid == 0x26u ? 8u << 20 : 0;
    }
}

static void chip_ids(void)
{
    const uint8_t tx[4] = { 0x9f, 0, 0, 0 };
    uint8_t rx[4] = { 0 };
    flash_do_cmd(tx, rx, sizeof tx);
    printf("flash: JEDEC %02x %02x %02x  %u MB\n", rx[1], rx[2], rx[3],
           rx[3] >= 20 && rx[3] < 32 ? 1u << (rx[3] - 20) : 0u);
    if (ps_answered)
        printf("psram: KGD %02x EID %02x  %u MB\n", ps_kgd, ps_eid,
               (unsigned)(psram_get_size() >> 20));
    else
        puts("psram: no answer on GP47  0 MB");
}

/* ---- 'J': the solder joints between the module and the bus chips ---------
 *
 * U1..U4 are always enabled and point at the module, so every one of their
 * outputs is held by the chip whatever the CPC does. The chip's own weak
 * pull cannot move a line that is held; it can move one that is not. So a
 * line that follows the pull is an open joint: at the module, at its header
 * or at the '245. It needs no CPC, and it cannot see a short, because with
 * no CPC every line reads the same.
 *
 * GP29 is the control: it only feeds an input of U5, so it MUST follow the
 * pull. If it does not, this check proves nothing on this board.
 *
 * GP27 and GP31 have resistors on the card instead: R37, 10 k, and R20, 1 k,
 * both to 3.3 V, which beat the pull-down.
 *
 * The input buffer is off while a pull-down settles, and the pin is read in
 * the first moments after it is switched on: on early RP2350 steppings
 * (erratum E9) an enabled input leaks enough to hold a floating pin up near
 * 2 V against the pull-down, which would pass an open joint as "held high". */
static bool __no_inline_not_in_flash_func(pulled_read)(uint pin, bool up)
{
    io_rw_32 *pad = &pads_bank0_hw->io[pin];
    const uint32_t base = (*pad & ~(PADS_BANK0_GPIO0_PUE_BITS |
                                    PADS_BANK0_GPIO0_PDE_BITS |
                                    PADS_BANK0_GPIO0_IE_BITS)) |
                          (up ? PADS_BANK0_GPIO0_PUE_BITS
                              : PADS_BANK0_GPIO0_PDE_BITS);
    *pad = base;
    busy_wait_us(300);
    const uint32_t irq = save_and_disable_interrupts();
    *pad = base | PADS_BANK0_GPIO0_IE_BITS;
    __asm volatile("nop\nnop\nnop\nnop\nnop\nnop");   /* the synchroniser */
    const bool v = gpio_get(pin);
    restore_interrupts(irq);
    return v;
}

/* Does the pin follow the pull, every time? An unconnected CPC side leaves
 * the '245's inputs floating, so a good line may read anything -- but not
 * exactly what we ask of it, sixteen times running. */
static bool follows_pull(uint pin, bool *down, bool *up)
{
    bool all = true;
    for (unsigned i = 0; i < 16; ++i) {
        *down = pulled_read(pin, false);
        *up   = pulled_read(pin, true);
        if (*down || !*up) all = false;
    }
    return all;
}

static void joints(void)
{
    static const struct { uint8_t pin; const char *net, *at; } line[] = {
        {  0, "D0",  "U1.18" }, {  1, "D1",  "U1.17" }, {  2, "D2",  "U1.16" },
        {  3, "D3",  "U1.15" }, {  4, "D4",  "U1.14" }, {  5, "D5",  "U1.13" },
        {  6, "D6",  "U1.12" }, {  7, "D7",  "U1.11" }, {  8, "A0",  "U2.18" },
        {  9, "A1",  "U2.17" }, { 10, "A2",  "U2.16" }, { 11, "A3",  "U2.15" },
        { 12, "A4",  "U2.14" }, { 13, "A5",  "U2.13" }, { 14, "A6",  "U2.12" },
        { 15, "A7",  "U2.11" }, { 16, "A8",  "U3.18" }, { 17, "A9",  "U3.17" },
        { 18, "A10", "U3.16" }, { 19, "A11", "U3.15" }, { 20, "A12", "U3.14" },
        { 21, "A13", "U3.13" }, { 22, "A14", "U3.12" }, { 23, "A15", "U3.11" },
        { 24, "/IORQ", "U4.18" }, { 25, "/RD", "U4.17" }, { 26, "/WR", "U4.16" },
        { 28, "/ROMEN", "U4.15" }, { 46, "/RSET", "U4.14" },
    };
    /* Both high at once is an idle Z80, which is a CPC that is switched on.
       R37's check lets go of DIR, so it is not for a live bus. */
    if (gpio_get(25) && gpio_get(26) && gpio_get(24)) {
        puts("joints: /IORQ, /RD and /WR all read high, as with a CPC that is");
        puts("  switched on. Switch it off, or take the card out. Not run.");
        return;
    }
    unsigned open = 0;
    bool d, u;
    for (unsigned i = 0; i < count_of(line); ++i) {
        gpio_init(line[i].pin);
        const bool f = follows_pull(line[i].pin, &d, &u);
        gpio_disable_pulls(line[i].pin);
        open += f;
        printf("joint GP%-2u %-7s %-6s %s\n", line[i].pin, line[i].net,
               line[i].at, f ? "OPEN" : u ? "held high" : "held low");
    }
    gpio_init(31);
    const bool r20 = pulled_read(31, false);
    printf("joint GP31 R20     1k     %s\n", r20 ? "held high" : "OPEN");
    open += !r20;
    gpio_set_dir(27, GPIO_IN);
    const bool r37 = pulled_read(27, false);
    bus_safe();
    printf("joint GP27 R37     10k    %s\n", r37 ? "held high" : "OPEN");
    open += !r37;
    gpio_init(29);
    const bool ctl = follows_pull(29, &d, &u);
    gpio_disable_pulls(29);
    printf("control GP29 (must follow the pull): %s\n",
           ctl ? "follows, the check is good" : "DOES NOT -- the check proves nothing");
    printf("joints: %u checked, %u open, control %s\n",
           (unsigned)count_of(line) + 2u, open, ctl ? "ok" : "BAD");
}

/* ---- 'L': MIDI OUT into our own MIDI IN ----------------------------------
 *
 * One 5-pin cable from J7 to J6 and the card tests both halves by itself:
 * R14, R15, both sockets, R19, D2, OK1 and R20. With no cable nothing may
 * come back, and an echo then would be a fault on the board. */
static void midi_loop(void)
{
    static const uint8_t pat[] = { 0x55, 0xaa, 0x00, 0xff, 0x0f, 0xf0, 0x01,
                                   0x80, 0x7f, 0xfe, 0x33, 0xcc };
    unsigned sent = 0, back = 0, bad = 0;
    midi_init();
    sleep_ms(5);
    while (uart_is_readable(MP3_UART)) (void)uart_getc(MP3_UART);
    for (unsigned r = 0; r < 20; ++r) {
        for (unsigned i = 0; i < sizeof pat; ++i) {
            uart_putc_raw(MP3_UART, (char)pat[i]);
            ++sent;
            if (!uart_is_readable_within_us(MP3_UART, 2000)) continue;
            ++back;
            if ((uint8_t)uart_getc(MP3_UART) != pat[i]) ++bad;
        }
    }
    printf("midi loop: %u sent, %u back, %u wrong -- %s\n", sent, back, bad,
           back == sent && !bad ? "ok" :
           back ? "FAULTY" : "nothing came back (is the cable in, J7 to J6?)");
}

static void audio_init(void)
{
    gpio_set_function(AUDIO_PIN, GPIO_FUNC_PWM);
    audio_slice = pwm_gpio_to_slice_num(AUDIO_PIN);
    audio_chan  = pwm_gpio_to_channel(AUDIO_PIN);

    pwm_config cfg = pwm_get_default_config();
    pwm_config_set_wrap(&cfg, AUDIO_WRAP);
    pwm_init(audio_slice, &cfg, true);
    pwm_set_chan_level(audio_slice, audio_chan, AUDIO_MID);
}

static void audio_park(void)
{
    pwm_set_chan_level(audio_slice, audio_chan, AUDIO_MID);
}

/* A sine of `hz` for `ms` at `amp` (127 is full scale), paced against
 * time_us_64 so it neither drifts nor depends on how long the loop body
 * takes. Returns the key that stopped it, or -1 if it ran to the end --
 * any key stops a tone, because whoever is running this has a meter in one
 * hand and a screwdriver in the other. */
static int tone(unsigned hz, unsigned ms, int amp)
{
    const uint64_t t0  = time_us_64();
    const uint64_t n   = ((uint64_t)ms * AUDIO_RATE) / 1000u;
    const uint32_t inc = (uint32_t)(((uint64_t)hz << 32) / AUDIO_RATE);
    uint32_t phase = 0;

    for (uint64_t i = 0; i < n; ++i) {
        busy_wait_until(from_us_since_boot(t0 + (i * 1000000ull) / AUDIO_RATE));
        pwm_set_chan_level(audio_slice, audio_chan,
                           (uint16_t)(AUDIO_MID + (sine256[phase >> 24] * amp) / 127));
        phase += inc;
        /* USB is far too slow to poll every sample. Every 256 of them is
         * about 12 ms, which reads as immediate and costs nothing between. */
        if ((i & 0xffu) == 0xffu) {
            const int c = getchar_timeout_us(0);
            if (c != PICO_ERROR_TIMEOUT) { audio_park(); return c; }
        }
    }
    audio_park();
    return -1;
}

/* Stepped, not glided. The point is to read the filter's shape off the
 * board, and a tone held for a quarter second while the console names its
 * frequency is far easier to judge than a glide nobody can place. */
static void audio_sweep(void)
{
    static const unsigned step[] = {
        100, 150, 220, 330, 470, 680, 1000, 1500,
        2200, 3300, 4700, 6800, 10000
    };
    puts("sweep: 250 ms a step, full scale -- any key stops");
    for (unsigned i = 0; i < count_of(step); ++i) {
        printf("  %5u Hz\n", step[i]);
        if (tone(step[i], 250, 127) >= 0) { puts("  stopped"); return; }
    }
    puts("sweep: done -- it should stay level all the way up.");
    puts("  both filter poles sit at 15.9 kHz, so 10 kHz is only 1.5 dB down");
    puts("  with SW2.2 open and 3 dB closed. If the top end falls away hard,");
    puts("  suspect C1/C2 rather than the switch.");
}

int main(void)
{
    stdio_init_all();
    leds_init();
    audio_init();
    i2c_bb_init();
    bus_safe();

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
        /* Audio stops the LED loop: a tone wants the console quiet, and
           nobody setting a trimmer wants the bar walking underneath it. */
        case 't': running = false;
                  puts("tone: 1 kHz, 3 s, full scale");
                  tone(1000, 3000, 127);            break;
        case 'v': running = false;
                  puts("tone: 1 kHz held -- set RV1 for line level at J9,");
                  puts("      RV2 for injection level. Any key stops it.");
                  tone(1000, 3600000u, 127);        break;
        case 'g': running = false;
                  audio_sweep();                    break;
        case 'm': running = false;
                  audio_park();
                  puts("audio parked at mid-scale: 1.65 V at F and at U6's");
                  puts("outputs, and 0 V the far side of C3 and C15 once they");
                  puts("have charged. That is the DC-block check.");  break;
        case 'y': running = false; mp3_probe();   break;
        case 'j': running = false;
                  puts("mp3: volume 15, then play track 1");
                  mp3_init();
                  mp3_cmd(0x06, 0, 15); mp3_listen(400);
                  mp3_cmd(0x03, 0, 1);  mp3_listen(800);  break;
        case 'n': running = false;
                  puts("mp3: stop");
                  mp3_init(); mp3_cmd(0x16, 0, 0); mp3_listen(500); break;
        case 'r': running = false;
                  puts("mp3: shuffle everything on the card (0x18)");
                  mp3_init(); mp3_cmd(0x18, 0, 0); mp3_listen(600); break;
        case 'e': running = false;
                  puts("mp3: next track (0x01)");
                  mp3_init(); mp3_cmd(0x01, 0, 0); mp3_listen(600); break;
        case 'f': running = false;
                  puts("mp3: previous track (0x02)");
                  mp3_init(); mp3_cmd(0x02, 0, 0); mp3_listen(600); break;
        case 'h': running = false;
                  puts("mp3: pause (0x0e) -- 'j' or '>' plays again");
                  mp3_init(); mp3_cmd(0x0e, 0, 0); mp3_listen(400); break;
        case '>': running = false;
                  puts("mp3: resume (0x0d)");
                  mp3_init(); mp3_cmd(0x0d, 0, 0); mp3_listen(400); break;
        case '+': case '-': {
            running = false;
            const bool up = (c == '+');
            printf("mp3: volume %s (0x%02x)\n", up ? "up" : "down",
                   up ? 0x04 : 0x05);
            mp3_init(); mp3_cmd(up ? 0x04 : 0x05, 0, 0); mp3_listen(400);
            break;
        }
        case 'u': running = false;
                  puts("serial: listening on GP31 for 5 s");
                  mp3_init();
                  if (mp3_listen(5000) == 0) puts("  nothing arrived");
                  break;
        case 'z': running = false; midi_out_test();    break;
        case 'Z': running = false; midi_in_test(10000); break;
        case 'L': running = false; midi_loop();   break;
        case 'J': running = false; joints();      break;
        case 'I': running = false; chip_ids();    break;
        case 'c': running = false; i2c_scan();    break;
        case 'd': running = false; ds3231_show();  break;
        /* Takes the time from the host rather than carrying a date in the
           binary, which would be stale the moment it was flashed. Seven
           bytes straight into registers 0x00..0x06, which is the layout the
           part already uses, so there is nothing to translate. */
        case 'k': {
            running = false;
            uint8_t t[7];
            for (unsigned i = 0; i < sizeof t; ++i) {
                const int v = getchar_timeout_us(2000000);
                if (v == PICO_ERROR_TIMEOUT) {
                    puts("set: timed out waiting for 7 bytes, nothing written");
                    goto set_done;
                }
                t[i] = (uint8_t)v;
            }
            i2c_start();
            bool ok = i2c_tx(DS3231 << 1) && i2c_tx(0x00);
            for (unsigned i = 0; ok && i < sizeof t; ++i) ok = i2c_tx(t[i]);
            i2c_stop();
            puts(ok ? "set: written" : "set: the clock did not acknowledge");
            if (ok) ds3231_show();
        set_done: break;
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
