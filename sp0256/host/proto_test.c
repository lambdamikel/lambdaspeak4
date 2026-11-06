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
#include "sp0256_speak.h"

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

/* The flash disc library, recorded rather than run: which requests reached
   it, with what. ls4_proto.c's own versions are weak. */
static int fd_calls, fd_status_calls; static uint8_t fd_sub, fd_n;
uint8_t ls4_flashdisc_cmd(uint8_t sub, uint8_t n) { fd_calls++; fd_sub = sub; fd_n = n; return 0; }
uint8_t ls4_flashdisc_status(void) { fd_status_calls++; return 1; }

static uint8_t ser[64]; static int ser_n;
void ls4_serial_write(uint8_t b) { if (ser_n < (int)sizeof ser) ser[ser_n++] = b; }

/* Bytes arriving on the MIDI cable. The real ls4_serial_read is weak, so this
   stands in for the UART and the tick drains it exactly as the firmware's
   main loop does. */
static uint8_t rx[LS4_SER_BUF + 128]; static int rx_n, rx_i;
int ls4_serial_read(uint8_t *b)
{
    if (rx_i >= rx_n) return 0;
    *b = rx[rx_i++];
    return 1;
}
static void midi_arrive(const uint8_t *p, int n)
{
    if (n > (int)sizeof rx) n = (int)sizeof rx;
    rx_n = n; rx_i = 0;
    memcpy(rx, p, (size_t)n);
    ls4_proto_tick(1);                    /* the drain lives in the tick */
}

/* The documented getter handshake: 0, then the value, then 255, then 0. The
   value is whatever was on the bus immediately before the 255. */
/* The documented poll: watch for 255 and take the byte seen just before it.
   Each read now advances the sequence, exactly as the PIO reports it. */
/* The bus LEDs' switch, as cpc_bus.c's strong hook receives it. */
static int act_arg = -1;
void ls4_act_leds(int on) { act_arg = on; }

/* &D0, x, argument: this card's own commands, where LambdaSpeak 3 never goes */
static void ext(uint8_t x, uint8_t arg)
{
    ls4_proto_write(LS4_CB_EXT); ls4_proto_write(x); ls4_proto_write(arg);
}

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
    check("voice letter used, not a digit -- &B2 is Harry, as on LS3",
          strstr(last_line,"[:nh]") != NULL, 1);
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
    /*  A reply is a sequence the CPC's reads walk through, so the reads have
        to happen here too -- the status call no longer advances it. And READY
        in serial mode is 16: see LS4_SER_READY, and WAIT &FBEE,16 in every
        one of LambdaSpeak 3's own MIDI demos. */
    ls4_proto_write(0xFF); ls4_proto_write(14);
    check("&FF 14 reports direct mode", ls4_proto_status(), 1);
    check("  and polling again does not lose it", ls4_proto_status(), 1);
    ls4_proto_read_event();
    check("  the read moved it to 0", ls4_proto_status(), 0);
    ls4_proto_read_event();
    check("  then READY, which is 16 not 32", ls4_proto_status(), 16);
    ls4_proto_read_event();
    check("  and it stays there", ls4_proto_status(), 16);

    {   /*  Monitor mode (&FF 10): poll for 1, write anything, read the byte.
            This is MIDIMON.BAS's loop, and the only specification of it. */
        static const uint8_t in2[] = { 0x90, 64 };
        ls4_proto_write(0xFF); ls4_proto_write(10);        /* RX monitor    */
        check("&FF 10 with nothing in yet is READY", ls4_proto_status(), 16);
        midi_arrive(in2, 2);
        check("a received byte shows as 1", ls4_proto_status(), 1);
        check("  and polling does not consume it", ls4_proto_status(), 1);
        ls4_proto_write(0);                                /* "hand it over" */
        check("  a write fetches &90", ls4_proto_status(), 0x90);
        ls4_proto_read_event(); ls4_proto_read_event();
        check("  then the second is waiting", ls4_proto_status(), 1);
        ls4_proto_write(0);
        check("  and it is 64", ls4_proto_status(), 64);
        ls4_proto_read_event(); ls4_proto_read_event();
        check("  buffer drained, back to READY", ls4_proto_status(), 16);
        /* A write in monitor mode must not reach the wire -- it is a fetch. */
        ser_n = 0;
        ls4_proto_write(0x55);
        check("  and the fetch wrote nothing to the UART", (long)ser_n, 0);

        /*  An overflow must not strand the reader. in_cur used to wrap to 0
            while read_cur stayed put, so `read_cur < in_cur` was false for
            ever and a monitor went silent permanently -- while the drum
            trigger carried on, because it reads the UART directly. */
        {
            static uint8_t flood[LS4_SER_BUF + 64];
            for (unsigned i = 0; i < sizeof flood; i++)
                flood[i] = (uint8_t)(0x30u + (i % 16u));
            midi_arrive(flood, (int)sizeof flood);
            /* the 0x55 fetch above left a reply in flight; walk it out */
            ls4_proto_read_event(); ls4_proto_read_event();
            check("after an overflow a byte is still reported waiting",
                  ls4_proto_status(), 1);
            ls4_proto_write(0);
            const long got = ls4_proto_status();
            ls4_proto_read_event(); ls4_proto_read_event();
            check("  and fetching one still works", got >= 0x30 && got <= 0x3F, 1);
            check("  and the stream keeps flowing", ls4_proto_status(), 1);
        }
    }

    /*  A bare &FF does NOT leave serial mode -- it is the command
        introducer there, so it swallows whatever follows. That is how a
        demo that resets with &FF and then selects &EA ends up still in
        serial mode, answering 16 to every read: Mike saw "10" printed
        forever by MIDIU.BAS after running MIDI.BAS first. */
    ls4_proto_write(0xFF); ls4_proto_write(0xEA);
    check("&FF &EA does not escape serial mode",
          ls4_proto_mode() == LS4_MODE_SERIAL, 1);
    ls4_proto_read_event(); ls4_proto_read_event();   /* drain any reply */
    /*  The point is that it answers something non-zero, which a caller
        polling "is a byte waiting" reads as yes and then takes as the byte.
        Which non-zero value depends on what serial mode is doing -- 16 for
        the idle listener, 1 while a monitor has something buffered -- and
        either is equally misleading. */
    check("  and &FBEE answers non-zero, which looks like data",
          ls4_proto_status() != 0, 1);

    ls4_proto_write(0xFF); ls4_proto_write(20);   /* the documented way out */
    check("&FF 20 leaves serial mode", ls4_proto_mode() != LS4_MODE_SERIAL, 1);

    printf("\nMP3 (the YX5300, through serial mode) -- MP3.BAS's frames:\n");
    {   /*  Exactly the bytes MP3.BAS writes to &FBEE for a module reset,
            including the doubled &FF that is how a literal 255 gets past the
            command introducer, and the &FF 2 that flushes the buffer. What
            should reach the UART is the plain 8-byte YX5300 frame. */
        static const uint8_t frame[] = {
            0x7E, 0xFF, 0xFF, 0x06, 0x0C, 0x00, 0x00, 0x00, 0xEF
        };
        static const uint8_t want[] = {
            0x7E, 0xFF, 0x06, 0x0C, 0x00, 0x00, 0x00, 0xEF
        };
        ls4_proto_reset();
        ls4_proto_write(0xF1);
        check("&F1 enters serial mode", ls4_proto_mode() == LS4_MODE_SERIAL, 1);
        ser_n = 0;
        for (unsigned i = 0; i < sizeof frame; i++) ls4_proto_write(frame[i]);
        check("buffered: nothing on the wire yet", (long)ser_n, 0);
        ls4_proto_write(0xFF); ls4_proto_write(2);        /* flush */
        check("&FF 2 sent the frame", (long)ser_n, (long)sizeof want);
        check("  and it is the 8-byte YX5300 frame",
              memcmp(ser, want, sizeof want) == 0, 1);
        check("  &FF &FF became one 255", ser[1], 0xFF);
        check("  then the length byte, not a second 255", ser[2], 0x06);

        /*  MP3ASK.BAS's side: &FF 3 says how many bytes came back and &FF 9
            hands them over. Both answer with a sequence the reads advance. */
        static const uint8_t reply[] = { 0x7E, 0xFF, 0x3F };
        midi_arrive(reply, 3);
        ls4_proto_write(0xFF); ls4_proto_write(3);
        check("&FF 3 counts 3 bytes received", ls4_proto_status(), 3);
        ls4_proto_read_event(); ls4_proto_read_event();
        check("  and the sequence returns to READY", ls4_proto_status(), 16);
        ls4_proto_write(0xFF); ls4_proto_write(9);
        check("&FF 9 gives the first byte", ls4_proto_status(), 0x7E);
        ls4_proto_read_event(); ls4_proto_read_event();
        ls4_proto_write(0xFF); ls4_proto_write(9);
        check("  then the second", ls4_proto_status(), 0xFF);
        ls4_proto_read_event(); ls4_proto_read_event();
        ls4_proto_write(0xFF); ls4_proto_write(9);
        check("  then the third", ls4_proto_status(), 0x3F);
        ls4_proto_read_event(); ls4_proto_read_event();
        ls4_proto_write(0xFF); ls4_proto_write(20);      /* and out again */
    }

    printf("\nMIDI (&D0 &42) -- the Ultimate MIDI Card's two ports:\n");
    ls4_proto_reset();
    ser_n = 0;
    ext(LS4_X_MIDI, 0);
    check("&D0 &42 enters MIDI mode", ls4_proto_mode() == LS4_MODE_MIDI, 1);

    {   /* OUT: every byte reaches the wire, and nothing is a command. */
        static const uint8_t note[] = { 0x90, 60, 100, 0x80, 60, 0 };
        for (unsigned i = 0; i < sizeof note; i++) ls4_proto_write(note[i]);
        check("a note on and off went out whole",
              memcmp(ser, note, sizeof note) == 0, 1);
        check("  all six bytes, none eaten", (long)ser_n, (long)sizeof note);
        ls4_proto_write(0xFF);
        check("&FF is System Reset on the wire, not a card reset",
              ser[ser_n-1], 0xFF);
        check("  and the mode survived it", ls4_proto_mode() == LS4_MODE_MIDI, 1);
    }

    /* IN: &FBFE says whether a byte is waiting, &FBEE says what it is, and
       only a read of &FBEE drops it. This is the one place in the protocol
       where the two ports do not answer alike. */
    check("nothing waiting yet",      ls4_proto_status_at(LS4_ADDR_DK),   0);
    check("  and the data port is 0", ls4_proto_status_at(LS4_ADDR_SSA1), 0);
    {
        static const uint8_t cc[] = { 0xB0, 7, 99 };
        midi_arrive(cc, 3);
    }
    check("a byte is waiting",        ls4_proto_status_at(LS4_ADDR_DK),   1);
    check("  it is &B0",              ls4_proto_status_at(LS4_ADDR_SSA1), 0xB0);
    for (int i = 0; i < 5; i++) ls4_proto_read_event_at(LS4_ADDR_DK);
    check("  polling &FBFE five times consumed nothing",
                                      ls4_proto_status_at(LS4_ADDR_SSA1), 0xB0);
    ls4_proto_read_event_at(LS4_ADDR_SSA1);
    check("  a read of &FBEE moved on to 7",
                                      ls4_proto_status_at(LS4_ADDR_SSA1), 7);
    ls4_proto_read_event_at(LS4_ADDR_MIRROR);
    check("  and &FAEE mirrors it, to 99",
                                      ls4_proto_status_at(LS4_ADDR_SSA1), 99);
    check("  still waiting",          ls4_proto_status_at(LS4_ADDR_DK),   1);
    ls4_proto_read_event_at(LS4_ADDR_SSA1);
    check("  buffer empty",           ls4_proto_status_at(LS4_ADDR_DK),   0);
    check("  the data port reads 0",  ls4_proto_status_at(LS4_ADDR_SSA1), 0);
    ls4_proto_read_event_at(LS4_ADDR_SSA1);
    check("  reading an empty buffer is harmless",
                                      ls4_proto_status_at(LS4_ADDR_SSA1), 0);

    {   /* Overflow drops the newest, as the original does: MIDI has no flow
           control, and overwriting the oldest would scramble a note stream
           rather than merely shorten it. */
        static uint8_t flood[300];
        for (unsigned i = 0; i < sizeof flood; i++) flood[i] = (uint8_t)(i + 1);
        midi_arrive(flood, (int)sizeof flood);
        int got = 0;
        while (ls4_proto_status_at(LS4_ADDR_DK)) {
            if (ls4_proto_status_at(LS4_ADDR_SSA1) != (uint8_t)(got + 1)) break;
            ls4_proto_read_event_at(LS4_ADDR_SSA1);
            got++;
        }
        check("a flood kept the oldest 127 in order", (long)got, 127);
        check("  and left the buffer empty",
              ls4_proto_status_at(LS4_ADDR_DK), 0);
    }

    /* Nothing else reports per-port, and the SSA-1 handshake depends on it. */
    ls4_proto_reset();
    check("SSA-1 SP0: &FBFE answers like &FBEE",
          ls4_proto_status_at(LS4_ADDR_DK),
          ls4_proto_status_at(LS4_ADDR_SSA1));
    check("  and that is what the no-argument form gives",
          ls4_proto_status(), ls4_proto_status_at(LS4_ADDR_SSA1));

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

    {   /*  The look-ahead the bus layer fills the read FIFO from. The FIFO's
            level says how many bytes are queued but not taken, so
            dl_peek(level) must be the next one to load -- and that has to
            stay true as reads advance the stream, or the CPC gets the wrong
            byte at full bus speed instead of a starved one. */
        ls4_proto_write(0xF7); ls4_proto_write(3); ls4_proto_write(1);
        uint8_t b;
        long lk = 1;
        for (unsigned a = 0; a < 4; a++)
            if (!ls4_proto_dl_peek(a, &b) || b != (uint8_t)(a & 0xFF)) lk = 0;
        check("dl_peek sees the next four bytes", lk, 1);

        /* Take two, as a CPC reading twice would, then look again. */
        ls4_proto_read_event(); ls4_proto_read_event();
        lk = 1;
        for (unsigned a = 0; a < 4; a++)
            if (!ls4_proto_dl_peek(a, &b) || b != (uint8_t)((a + 2) & 0xFF)) lk = 0;
        check("  and follows the stream as reads advance it", lk, 1);

        /* Walk to the end and check the look-ahead stops rather than wraps. */
        for (unsigned i = 2; i < LD_PAGE_BYTES; i++) ls4_proto_read_event();
        check("  nothing left to look ahead at", ls4_proto_dl_peek(0, &b), 0);
        check("  and the stream is closed", ls4_proto_read_pending(), 0);
    }

    {   /*  DRUMUP.BAS's sequence exactly, on the top page: 7 is coprime with
            256, so (i*7+13) covers every value twice over -- &FF and &EE
            included, which is what would catch an escape or a starved read.
            Page 255 is the one the disc program uses, because a kit loads
            from page 0 up and the top page is the safe one to disturb. */
        ls4_proto_write(0xF9); ls4_proto_write(255); ls4_proto_write(1);
        for (unsigned i = 0; i < LD_PAGE_BYTES; i++)
            ls4_proto_write((uint8_t)((i * 7u + 13u) & 0xFFu));
        ls4_proto_write(0xF7); ls4_proto_write(255); ls4_proto_write(1);
        long rt = 1;
        for (unsigned i = 0; i < LD_PAGE_BYTES; i++) {
            if (ls4_proto_status() != (uint8_t)((i * 7u + 13u) & 0xFFu)) { rt = 0; break; }
            ls4_proto_read_event();
        }
        check("page 255 round-trips DRUMUP.BAS's pattern", rt, 1);
        check("  and the stream closed", ls4_proto_read_pending(), 0);
        /* The top page is the last one the protocol can name: one byte of
           page number, 512 bytes a page, 128 KB of store. */
        check("  page 255 is the end of the store",
              (long)((255u + 1u) * LD_PAGE_BYTES), (long)LD_STORE_BYTES);
    }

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

    /*  Nor may a reset deselect it. The CPC's ROM select is the CPC's state,
        and an RSX sending &FF is executing from the ROM in question: until
        2026-11-05 the reset ended with ld_rom_select(ROM_NUM_NONE), so
        |MIDIOFF outside MIDI mode -- &FF &20 -- pulled its own ROM out. */
    ls4_proto_write(0xFF);
    check("&FF leaves the selected ROM selected", ld_rom_active_slot(), 1);
    ls4_proto_write(0x20);
    ls4_proto_write(0xF1);
    ls4_proto_write(0xFF); ls4_proto_write(20);
    check("leaving serial mode leaves it selected too", ld_rom_active_slot(), 1);
    check("  which did leave", ls4_proto_mode() == LS4_MODE_SERIAL, 0);
    ext(LS4_X_MIDI, 0);
    ls4_proto_write(0xFF); ls4_proto_write(0x20);
    check("and so does leaving MIDI mode", ld_rom_active_slot(), 1);
    check("  which did leave", ls4_proto_mode() == LS4_MODE_MIDI, 0);

    /*  |MIDIOFF, exactly: &FF then 20 -- decimal, serial mode's way out.
        It sent &20 until 2026-11-05, which serial mode takes as the parity
        command: it stayed in serial mode, and the next RSX's first byte
        became the parity. Mike: "after |MIDISER, |MIDIOFF, |FLASHDISCS
        still said that MIDI is on". */
    printf("\n|MIDIOFF (&FF 20) leaves both modes, and the next getter works:\n");
    {   static const uint8_t midiser[] = { 0xF1, 0xFF, 16, 0xFF, 30, 6 };
        for (unsigned i = 0; i < sizeof midiser; i++) ls4_proto_write(midiser[i]);
        check("|MIDISER: serial mode", ls4_proto_mode() == LS4_MODE_SERIAL, 1);
        ls4_proto_write(0xFF); ls4_proto_write(20);
        check("|MIDIOFF leaves it", ls4_proto_mode() == LS4_MODE_SERIAL, 0);
        ls4_proto_write(0xC9);
        check("  and a getter answers", read_getter(), LS4_FIRMWARE_VERSION);
        ext(LS4_X_MIDI, 0);
        check("|MIDI: MIDI mode", ls4_proto_mode() == LS4_MODE_MIDI, 1);
        ls4_proto_write(0xFF); ls4_proto_write(20);
        check("|MIDIOFF leaves that too", ls4_proto_mode() == LS4_MODE_MIDI, 0);
        ls4_proto_write(0xC9);
        check("  and a getter answers", read_getter(), LS4_FIRMWARE_VERSION);
    }

    /*  ... and from a speech mode it says nothing. The &FF resets, and the
        20 used to be spoken: allophone 20, "ay". LambdaSpeak 3 was rebooting
        for 15 ms after &FF and never heard it. */
    printf("\n|MIDIOFF from a speech mode is silent:\n");
    {   /* &FF empties the queue, so each count starts from it. */
        ls4_proto_reset(); ls4_proto_tick(1000);
        ls4_proto_write(0xFF); ls4_proto_write(20);
        check("&FF 20: no allophone", sp0256_speak_queued(), 0);
        ls4_proto_write(20);
        check("  a second 20 is speech", sp0256_speak_queued(), 1);
        ls4_proto_write(0xFF); ls4_proto_write(21);
        check("&FF 21: any other byte is speech", sp0256_speak_queued(), 1);
        ls4_proto_write(0xFF); ls4_proto_tick(1020); ls4_proto_write(20);
        check("&FF, 20 ms, 20: speech", sp0256_speak_queued(), 1);
        ls4_proto_write(0xE1); ls4_proto_write(0xFF); ls4_proto_tick(1025);
        ls4_proto_write(20);
        check("from |DK, &FF 20 is silent too", sp0256_speak_queued(), 0);
        check("  and leaves SSA-1 SP0", ls4_proto_mode() == LS4_MODE_SSA1_SP0, 1);
    }

    /*  LambdaSpeak 3's own bytes, given back. The Wrath of the MCPC opens
        with &FF, &E8 (confirmations off), &EF (Epson), &AD (volume), &EB
        (non-blocking): &E8 was |SPO here, which swallowed the rest, left
        the card in SSA-1 SP0 and spoke the game's English as allophones. */
    printf("\nLambdaSpeak 3's bytes (Wrath of the MCPC's setup):\n");
    {   static const uint8_t wrath[] = { 0xFF, 0xE8, 0xEF, 0xAD, 0xEB };
        for (unsigned i = 0; i < sizeof wrath; i++) ls4_proto_write(wrath[i]);
        check("&FF &E8 &EF &AD &EB: Epson mode", ls4_proto_mode() == LS4_MODE_EPSON, 1);
        last_line[0] = 0;
        ls4_proto_write(0xDF);
        { const char *t = "End of line."; while (*t) ls4_proto_write((uint8_t)*t++); }
        ls4_proto_write(13);
        check("  a line is spoken by DECtalk", strstr(last_line, "End of line.") != NULL, 1);
        check("  and nothing by the SP0256", sp0256_speak_queued(), 0);
        ls4_proto_write(0xC9);
        check("  and a getter still answers", read_getter(), LS4_FIRMWARE_VERSION);
    }
    /*  Its voices: &B2 for the MCPC, &B4 for Bit, &B1 for Tron -- LambdaSpeak
        3's chip's numbering, Harry, Ursula, Paul. And the Epson parser's
        ":-)X" inside the text, which this card read out until 2026-11-05. */
    {   static const struct { uint8_t b; const char *letter; } v[] = {
            { 0xB1, "[:np]" }, { 0xB2, "[:nh]" }, { 0xB3, "[:nb]" }, { 0xB4, "[:nu]" },
            { 0xB5, "[:nd]" }, { 0xB6, "[:nk]" }, { 0xB7, "[:nf]" }, { 0xB8, "[:nr]" },
            { 0xB9, "[:nw]" } };
        int bad = 0;
        for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++) {
            ls4_proto_write(v[i].b);
            ls4_proto_write('a'); ls4_proto_write(13);
            if (!strstr(last_line, v[i].letter)) { bad++; printf("  &%02X -> %s\n", v[i].b, last_line); }
        }
        check("&B1-&B9 are LambdaSpeak 3's voices, Paul to Wendy", bad, 0);
        { const char *t = ":-)1 End of line. :-)4 /\\hi\\/ >>fast<< __now ##psst";
          while (*t) ls4_proto_write((uint8_t)*t++); }
        ls4_proto_write(13);
        printf("  %s\n", last_line);
        check("  :-)1 is Harry and :-)4 Dennis, in the line",
              strstr(last_line, "[:nh] End of line. [:nd] hi fast now psst") != NULL, 1);
        ls4_proto_write(0xEE);
        { const char *t = ":-)1 x"; while (*t) ls4_proto_write((uint8_t)*t++); }
        ls4_proto_write(13);
        check("  DECtalk mode leaves them alone", strstr(last_line, ":-)1 x") != NULL, 1);
    }
    ls4_proto_reset();
    ls4_proto_write(0xEA);
    check("&EA (blocking on) is not MIDI", ls4_proto_mode() == LS4_MODE_MIDI, 0);
    ls4_proto_write(0xC3); ls4_proto_write(0xE1);
    check("&C3 takes no parameter: &E1 after it is obeyed", ls4_proto_mode() == LS4_MODE_DK_SP0, 1);
    ls4_proto_write(0xC5); ls4_proto_write(0xEE);
    check("&C5 takes none either", ls4_proto_mode() == LS4_MODE_DECTALK, 1);
    last_line[0] = 0; ls4_proto_write(0xC3);
    check("&C3 speaks the mode", strstr(last_line, "DecTalk mode.") != NULL, 1);
    last_line[0] = 0; ls4_proto_write(0xE8); ls4_proto_write(0xC3);
    check("  not after &E8", last_line[0], 0);
    ls4_proto_write(0xE9); ls4_proto_write(0xC3);
    check("  and again after &E9", strstr(last_line, "DecTalk mode.") != NULL, 1);
    ls4_proto_write(0xE8); ls4_proto_write(0xFF); last_line[0] = 0; ls4_proto_write(0xC3);
    check("  &FF turns them back on", last_line[0] != 0, 1);

    printf("\nthis card's own, behind &D0:\n");
    ls4_proto_reset(); ls4_proto_tick(5000);
    ext(LS4_X_SPO, 0);
    { const char *t = "HELLO"; while (*t) ls4_proto_write((uint8_t)*t++); }
    check("  nothing spoken before the CR", sp0256_speak_queued(), 0);
    ls4_proto_write(13);
    check("&D0 &40, HELLO, CR: the SP0256 says it", sp0256_speak_queued() > 2, 1);
    ls4_proto_reset();
    ext(LS4_X_SPO, 0);
    ls4_proto_write('H'); ls4_proto_write('I'); ls4_proto_write(0xEE);
    check("  a control byte ends a line with no CR, and is obeyed",
          ls4_proto_mode() == LS4_MODE_DECTALK, 1);
    ls4_proto_write('O'); ls4_proto_write('K'); ls4_proto_write(13);
    check("  then text is DECtalk's again", strstr(last_line, "OK") != NULL, 1);
    ext(LS4_X_ACTLED, 0);
    check("&D0 &45 0 (|BUSLED,0) switches the LEDs off", act_arg, 0);
    ls4_proto_write(LS4_CB_DECTALK);
    ext(LS4_X_ACTLED, 1);
    check("  &D0 &45 1 on again, from DECtalk mode", act_arg, 1);
    ext(LS4_X_ACTLED, 0);
    check("  and off, from DECtalk mode", act_arg, 0);
    ls4_proto_reset();
    ext(LS4_X_PC_STATUS, 0);
    check("&D0 &44 answers as a getter", read_getter() >= 0, 1);

    printf("\nflash discs (&D0, &80+sub, n -- and never &F2/&F3):\n");
    ls4_proto_reset();
    ls4_proto_write(0xD0); ls4_proto_write(0x84); ls4_proto_write(3);
    check("&D0 &84 3 asks for erase", fd_calls == 1 && fd_sub == 4 && fd_n == 3, 1);
    check("  and answers as a getter", read_getter(), 0);
    ls4_proto_write(0xD0); ls4_proto_write(0x80); ls4_proto_write(0);
    check("&D0 &80 0 is the job's status", fd_status_calls, 1);
    check("  as a getter", read_getter(), 1);
    check("&D0 &80 did not touch slot 0's number", ld_rom_number(0), ROM_NUM_NONE);
    /* TFM's |GETFMODE: &F2, one read, then whatever the program says next --
       here a PA5 pause and allophone 3, which &F2-as-a-command took for
       "erase flash disc 3" for a day. */
    ls4_proto_reset();
    {   int before = fd_calls, sbefore = fd_status_calls;
        ls4_proto_write(0xF2); (void)read_handshake();
        ls4_proto_write(0x04); ls4_proto_write(0x03);
        ls4_proto_write(0xF3); (void)read_handshake();
        check("|GETFMODE then PA5, 3 reaches no flash disc", fd_calls - before, 0);
        check("&F3 (|XBLKON) asks the library nothing", fd_status_calls - sbefore, 0);
    }

    printf("\nLED bar -- ten segments: meter on 0-4, mode on 5-9:\n");
    ls4_proto_reset();
    /* Reset comes up in SSA1_SP0, not SSA1_EMU -- the card's power-up voice
       is the 1985 part now, and 01001 is its pattern. */
    check("reset: SSA1 SP0 on the top five", ls4_leds_get() >> 5, 0x09);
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

    /* &F8FF clears a half-sent command and nothing else. NOT MIDI mode: the
       firmware writes &F8FF when RUN" starts a program, and |MIDI, RUN"TRACKER
       lost MIDI mode before TRACKER played a note (2026-11-05). */
    ext(LS4_X_MIDI, 0);
    ser_n = 0;
    check("&F8FF: MIDI mode stays", ls4_proto_cpc_reset() == NULL, 1);
    check("  still MIDI", ls4_proto_mode(), LS4_MODE_MIDI);
    check("  and nothing sent to the synth", ser_n, 0);
    ls4_proto_write(0xFF); ls4_proto_write(20);        /* |MIDIOFF */
    ls4_proto_write(LS4_CB_ECHO);
    check("  echo mode stays too", ls4_proto_cpc_reset() == NULL, 1);
    check("  still echo", ls4_proto_mode(), LS4_MODE_ECHO);
    ls4_proto_write(0xFF);                             /* &FF leaves echo */
    ls4_proto_write(0xD0); ls4_proto_write(0x83);       /* two of &D0's three */
    check("  from a half-sent command", ls4_proto_cpc_reset() != NULL, 1);
    ls4_proto_write(0xC9);
    check("  and the next one works", read_getter(), LS4_FIRMWARE_VERSION);
    ls4_proto_write(LS4_CB_DECTALK);
    check("  DECtalk mode is left alone", ls4_proto_cpc_reset() == NULL, 1);
    check("  still DECtalk", ls4_proto_mode(), LS4_MODE_DECTALK);
    ls4_proto_write(0xE2);

    printf("\n%s\n", fails ? "FAILURES" : "all checks passed");
    return fails ? 1 : 0;
}
