/* Exercises the LambdaSpeak control-byte groups that have no audio of their
   own -- settings, getters, the clock, serial and the sample store -- and
   checks each against what LambdaSpeak 3 documents.
   LambdaSpeak 4, GPL-3. */
#include <stdio.h>
#include <string.h>
#include "ls4_proto.h"
#include "ls4_rtc.h"
#include "ls4_serial.h"
#include "lambdadrum.h"
#include "rom_emu.h"
#include "ls4_serial_mode.h"
#include "ls4_leds.h"

static int fails;
static void check(const char *what, long got, long want)
{
    int ok = got == want;
    if (!ok) fails++;
    printf("  %-46s %5ld %s\n", what, got, ok ? "ok" : "FAIL");
    if (!ok) printf("  %-46s %5ld expected\n", "", want);
}

/* A fixed clock, so the spoken output is reproducible. */
int ls4_rtc_get(ls4_time_t *t)
{
    t->sec = 7; t->min = 5; t->hour = 9; t->weekday = 3;
    t->date = 24; t->month = 9; t->year = 26; t->temp_c = 21;
    return 1;
}

static char last_line[512];
int ls4_speak_line(const char *t) { snprintf(last_line,sizeof last_line,"%s",t); return 1; }
int ls4_speak_idle(void) { return 1; }

static uint8_t ser[64]; static int ser_n;
void ls4_serial_write(uint8_t b) { if (ser_n < (int)sizeof ser) ser[ser_n++] = b; }

/* The documented getter handshake: 0, then the value, then 255, then 0. The
   value is whatever was on the bus immediately before the 255. */
/* The documented poll: watch for 255 and take the byte seen just before it.
   Each read now advances the sequence, exactly as the PIO reports it. */
static long read_getter(void)
{
    long prev = -1, v;
    for (int i = 0; i < 40; i++) {
        v = ls4_proto_status();
        ls4_proto_read_event();
        if (v == 255) return prev;
        prev = v;
    }
    return -2;
}

/* &C7: one command, one read, one value. */
static long read_handshake(void)
{
    long v = ls4_proto_status();
    ls4_proto_read_event();
    return v;
}

int main(void)
{
    ld_init(11025);
    ls4_proto_reset();

    printf("settings (&8x-&Bx), read back through the getters:\n");
    ls4_proto_write(0xB3);  check("&B3 voice 3 -> &CD", (ls4_proto_write(0xCD), read_getter()), 3);
    ls4_proto_write(0xA7);  check("&A7 volume 7 -> &CE", (ls4_proto_write(0xCE), read_getter()), 7);
    ls4_proto_write(0x95);  check("&95 rate 5 -> &CC", (ls4_proto_write(0xCC), read_getter()), 5);
    ls4_proto_write(0x84);  check("&84 flush delay 4 -> &CA", (ls4_proto_write(0xCA), read_getter()), 4);
    ls4_proto_write(0xB0);  check("&B0 default voice -> &CD", (ls4_proto_write(0xCD), read_getter()), 1);
    ls4_proto_write(0xA0);  check("&A0 default volume -> &CE", (ls4_proto_write(0xCE), read_getter()), 13);
    ls4_proto_write(0xC9);  check("&C9 firmware version", read_getter(), LS4_FIRMWARE_VERSION);

    printf("\nthe settings reach DECtalk (not '[:n0]', which it reads aloud):\n");
    ls4_proto_write(0xB2); ls4_proto_write(0x96);
    ls4_proto_write(0xEE);                       /* DECtalk mode */
    for (const char *p = "hi"; *p; p++) ls4_proto_write((uint8_t)*p);
    ls4_proto_write(0xDE);                       /* flush */
    printf("  %s\n", last_line);
    check("voice letter used, not a digit", strstr(last_line,"[:nb]") != NULL, 1);
    check("rate 6 -> 165 words/min", strstr(last_line,"[:rate 165]") != NULL, 1);

    printf("\nread-triggered handshake:\n");
    /* Reads drive the sequence, so the getter delay commands change nothing
       -- which is the point. Same answer whichever is selected. */
    for (unsigned d = 0; d < 3; d++) {
        ls4_proto_write((uint8_t[]){0xE4, 0xE0, 0xE5}[d]);
        ls4_proto_write(0xC9);
        check("  delay setting makes no difference", read_getter(), LS4_FIRMWARE_VERSION);
    }
    /* Exactly the documented sequence, one step per read. In DECtalk mode
       the ready byte is 32. */
    ls4_proto_write(0xB4);                          /* voice 4, to have a value */
    ls4_proto_write(0xCD);
    check("  step 1 is busy, 0", ls4_proto_status(), 0);
    ls4_proto_read_event();
    check("  step 2 is the value", ls4_proto_status(), 4);
    ls4_proto_read_event();
    check("  step 3 is the 255 sentinel", ls4_proto_status(), 255);
    ls4_proto_read_event();
    check("  step 4 is 0", ls4_proto_status(), 0);
    ls4_proto_read_event();
    check("  then the mode's ready byte", ls4_proto_status(), 32);

    /* &C7 shortens it to one read. */
    ls4_proto_write(LS4_CB_HANDSHAKE);
    ls4_proto_write(0xC9);
    check("&C7: one read gives the value", read_handshake(), LS4_FIRMWARE_VERSION);
    check("  and the card is ready again", ls4_proto_status(), 32);
    ls4_proto_write(0xCD);
    check("&C7: again, no sentinel", read_handshake(), 4);

    /* &E4 asks for timed getters, which is also how you leave handshake
       mode -- no byte spent on an off switch. */
    ls4_proto_write(0xE4);
    ls4_proto_write(0xCD);
    check("&E4 returns to the five-step protocol", read_getter(), 4);

    printf("\nclock (&DD, &DC, &D3-&D9):\n");
    ls4_proto_write(0xDD); printf("  &DD %s\n", last_line);
    ls4_proto_write(0xDC); printf("  &DC %s\n", last_line);
    ls4_proto_write(0xD1); printf("  &D1 %s\n", last_line);
    ls4_proto_write(0xD3); check("&D3 hours",   read_getter(), 9);
    ls4_proto_write(0xD4); check("&D4 minutes", read_getter(), 5);
    ls4_proto_write(0xD8); check("&D8 date",    read_getter(), 24);
    ls4_proto_write(0xD2); check("&D2 temperature", read_getter(), 21);

    printf("\nserial (&F1) -- the MP3 and MIDI path:\n");
    ls4_proto_reset();
    ls4_proto_write(LS4_CB_SERIAL);
    ls4_proto_write(0xFF); ls4_proto_write(16);   /* direct mode on */
    ser_n = 0;
    /* A Catalex MP3 play command. Its second byte is &FF, which inside
       serial mode introduces a command -- so it has to be escaped as &FF
       &FF, and must arrive as a single 255. */
    const uint8_t mp3[] = { 0x7E, 0xFF, 0x06, 0x03, 0x00, 0x00, 0x01, 0xEF };
    for (unsigned i = 0; i < sizeof mp3; i++) {
        if (mp3[i] == 0xFF) ls4_proto_write(0xFF);   /* escape it */
        ls4_proto_write(mp3[i]);
    }
    check("bytes reaching the UART", ser_n, (long)sizeof mp3);
    check("&FF &FF sent one 255, not two", memcmp(ser, mp3, sizeof mp3) == 0, 1);

    printf("\n  baud table -- index 6 is why MIDI needs no commands:\n");
    printf("    index 2 = %u, index 6 = %u\n",
           ls4_serial_baud(2), ls4_serial_baud(6));
    check("index 6 is MIDI baud", (long)ls4_serial_baud(6), 31250);

    ls4_proto_write(0xFF); ls4_proto_write(30); ls4_proto_write(6);  /* MIDI */
    ls4_proto_write(0xFF); ls4_proto_write(14);
    check("&FF 14 reports direct mode", ls4_proto_status(), 1);
    check("  then 0", ls4_proto_status(), 0);
    check("  then ready", ls4_proto_status(), 32);

    ls4_proto_write(0xFF); ls4_proto_write(20);   /* the documented way out */
    check("&FF 20 leaves serial mode", ls4_proto_mode() != LS4_MODE_SERIAL, 1);

    printf("\nsample store (&FE upload, &F7 download, &F8 erase):\n");
    ls4_proto_write(0xF9);                       /* upload, no test playback */
    ls4_proto_write(3);                          /* start page 3 */
    ls4_proto_write(1);                          /* one page */
    for (unsigned i = 0; i < LD_PAGE_BYTES; i++)
        ls4_proto_write((uint8_t)(i & 0xFF));    /* payload includes 0xFF, 0xEE... */
    check("page 3 byte 0",   ld_store()[3*LD_PAGE_BYTES + 0],   0);
    check("page 3 byte 255", ld_store()[3*LD_PAGE_BYTES + 255], 255);
    check("upload left the mode", ls4_proto_mode() != LS4_MODE_LAMBDADRUM, 1);

    ls4_proto_write(0xF7); ls4_proto_write(3); ls4_proto_write(1);
    /* A download is read-driven too: each byte is handed over when the CPC
       actually takes the previous one. */
    long ok = 1;
    for (unsigned i = 0; i < LD_PAGE_BYTES; i++) {
        if (ls4_proto_status() != (uint8_t)(i & 0xFF)) { ok = 0; break; }
        ls4_proto_read_event();
    }
    check("&F7 reads the same page back", ok, 1);
    check("  and stops at the end", ls4_proto_read_pending(), 0);

    ls4_proto_write(0xF8);
    check("&F8 erase leaves 0xFF", ld_store()[3*LD_PAGE_BYTES + 10], 255);

    printf("\nexpansion ROM (&F6 upload, &D0 assign):\n");
    ls4_proto_reset();

    /* Off by default, and that matters: plenty of CPCs already have a ROM
       board, and a card that woke up claiming a number would put two
       drivers on the data bus and on ROMDIS at once. A zero-initialised
       map would claim ROM 0 -- BASIC -- which is the worst case. */
    for (unsigned sl = 0; sl < ROM_SLOTS; sl++)
        check("  fresh slot answers to nothing", ld_rom_number(sl), ROM_NUM_NONE);
    for (unsigned n = 0; n < 16; n++) {
        ld_rom_select((uint8_t)n);
        if (ld_rom_active_slot() != -1) { fails++; printf("  slot claimed ROM %u  FAIL\n", n); }
    }
    check("  no ROM number is claimed at all", ld_rom_active_slot(), -1);
    ls4_proto_write(0xF6); ls4_proto_write(1);       /* slot 1 */
    for (unsigned i = 0; i < ROM_SIZE; i++)
        ls4_proto_write((uint8_t)(i * 7u));
    check("slot 1 byte 0",     ld_rom_image(1)[0],     0);
    check("slot 1 byte 100",   ld_rom_image(1)[100],   (uint8_t)(100*7));
    check("slot 1 last byte",  ld_rom_image(1)[ROM_SIZE-1], (uint8_t)((ROM_SIZE-1)*7));
    check("slot 0 untouched",  ld_rom_image(0)[100],   0);

    check("nothing answers before a number is assigned", ld_rom_active_slot(), -1);
    ls4_proto_write(0xD0); ls4_proto_write(1); ls4_proto_write(6);  /* slot 1 -> ROM 6 */

    /* The CPC broadcasts the ROM number to every expansion; only ours answers. */
    ld_rom_select(6);  check("&DF00,6 selects slot 1", ld_rom_active_slot(), 1);
    ld_rom_select(2);  check("&DF00,2 is another card", ld_rom_active_slot(), -1);
    ld_rom_select(6);  check("and back again", ld_rom_active_slot(), 1);
    /* 255 is the off switch: no separate enable byte, which leaves &C4 to
       LambdaSpeak FS's echo-byte mode. */
    ls4_proto_write(0xD0); ls4_proto_write(1); ls4_proto_write(255);
    check("&D0 slot 255 stops it answering", ld_rom_active_slot(), -1);

    /* Neither a reset nor a power cycle may lose the assignment: the CPC
       only scans for expansion ROMs during its boot ROM walk, so a map that
       did not survive would mean the ROM was never found. */
    ls4_proto_write(0xD0); ls4_proto_write(1); ls4_proto_write(6);
    ls4_proto_write(0xFF);
    check("reset keeps the ROM number", ld_rom_number(1), 6);
    check("reset keeps the image",      ld_rom_image(1)[100], (uint8_t)(100*7));
    ld_rom_select(6);
    check("and it still answers",       ld_rom_active_slot(), 1);

    printf("\nLED bar -- ten segments: meter on 0-4, mode on 5-9:\n");
    ls4_proto_reset();
    check("reset: SSA1 emu on the top five", ls4_leds_get() >> 5, 0x11);
    ls4_proto_write(0xEE);
    check("&EE: DECtalk", ls4_leds_get() >> 5, 0x10);
    ls4_proto_write(0xE3);
    check("&E3: Amdrum", ls4_leds_get() >> 5, 0x04);

    /* The point of ten segments: audio never hides the mode, however
       continuously it plays. */
    ls4_leds_level(30000);
    check("  meter full on the bottom five", ls4_leds_get() & 0x1F, 0x1F);
    check("  and Amdrum still legible above it", ls4_leds_get() >> 5, 0x04);

    for (int i = 0; i < 6; i++) ls4_leds_tick();
    check("  meter decays to nothing", ls4_leds_get() & 0x1F, 0);
    check("  mode unaffected", ls4_leds_get() >> 5, 0x04);
    ls4_leds_level(2000);
    check("  a quiet hit lights two", ls4_leds_get() & 0x1F, 0x03);

    /* A byte spans the bottom eight, so it lends three mode lights. */
    ls4_proto_write(0xF0); ls4_proto_write(0xA5);
    check("&F0 puts a byte across 0-7", ls4_leds_get() & 0xFF, 0xA5);
    ls4_proto_write(0xE2);
    check("a mode change takes the bar back", ls4_leds_get() >> 5, 0x09);

    ls4_proto_write(LS4_CB_ECHO);
    ls4_proto_write(0x3C);
    check("&C4 echoes", ls4_leds_get() & 0xFF, 0x3C);
    ls4_leds_level(30000);
    check("  and audio cannot take it", ls4_leds_get() & 0xFF, 0x3C);
    ls4_proto_write(0xFF);
    check("&FF leaves echo-byte mode", ls4_proto_mode() != LS4_MODE_ECHO, 1);

    printf("\n%s\n", fails ? "FAILURES" : "all checks passed");
    return fails ? 1 : 0;
}
