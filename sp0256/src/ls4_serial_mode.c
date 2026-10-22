/* LambdaSpeak 3's serial mode. LambdaSpeak 4, GPL-3. */
#include "ls4_serial_mode.h"
#include "ls4_serial.h"
#include "lambdadrum.h"
#include "ls4_leds.h"
#include <string.h>

/* The rates LambdaSpeak 3 offers, by index. 6 is MIDI, which is why MIDI
   needs no command group of its own. */
static const uint32_t baud_table[16] = {
    2400, 4800, 9600, 14400, 19200, 28800, 31250, 38400,
    57600, 76800, 115200, 208333, 250000, 312500, 416667, 625000
};

uint32_t ls4_serial_baud(uint8_t i) { return baud_table[i & 15u]; }

static uint8_t  cfg_baud = 2, cfg_width = 8, cfg_parity, cfg_stop = 1;
static uint8_t  direct_mode;          /* 0 = buffered, LambdaSpeak 3's default */
static uint8_t  monitor;              /* &FF 10 / &FF 50: realtime pass-through */
static uint8_t  monitor_tx;           /* &FF 50 also sends                      */
static uint8_t  left;

static uint8_t  buf[LS4_SER_BUF];
static unsigned in_cur, read_cur;

/* &FF has been seen; the next byte is a command, or another &FF for a
   literal 255. Some commands take arguments, counted down in arg_want. */
static uint8_t  esc, cmd, arg_want, arg_n, arg[2];

/* The reply protocol inside serial mode is not the clock's: a value appears,
   then 0, then 32. No 255 synchronisation byte, because a serial byte can
   legitimately be 255. */
static uint8_t  reply_stage, reply_val;

static void reply(uint8_t v) { reply_val = v; reply_stage = 1; }

static void apply_config(void)
{
    ls4_serial_open(baud_table[cfg_baud & 15u], cfg_width,
                    cfg_parity == 1 ? 'O' : cfg_parity == 2 ? 'E' : 'N',
                    cfg_stop);
}

void ls4_serialmode_enter(void)
{
    in_cur = read_cur = 0;
    esc = arg_want = reply_stage = 0;
    monitor = monitor_tx = left = 0;
    direct_mode = 0;
    apply_config();
}

int ls4_serialmode_left(void) { return left; }

static void tx(uint8_t b)
{
    if (cfg_baud == 6u) ls4_midi_meter(b, 0);   /* MIDI baud: light the bar */
    if (direct_mode || monitor_tx) { ls4_serial_write(b); return; }
    if (in_cur < LS4_SER_BUF) buf[in_cur++] = b;   /* shared send/receive */
}

static void store_rx(uint8_t b)
{
    /*  Overflow restarts the buffer, as LambdaSpeak 3's did -- but it has to
     *  take the read cursor with it.
     *
     *  This moved in_cur back to 0 and left read_cur where it was, so
     *  `read_cur < in_cur` became false and stayed false: the status reported
     *  "nothing waiting" for ever and a monitor stopped dead. At 31250 baud
     *  that is 3125 bytes a second against a BASIC loop reading perhaps
     *  fifty, so 524 bytes last about a sixth of a second and the reader is
     *  stranded almost at once. Mike saw MIDIIN.BAS print a burst of bytes,
     *  stop, and never recover -- while the LambdaDrum samples kept
     *  triggering, because midi_byte() reads the UART directly and never
     *  touches this buffer.
     *
     *  Bytes are still lost when a monitor cannot keep up; that is arithmetic,
     *  not a bug. Losing the *stream* is the bug. */
    if (in_cur >= LS4_SER_BUF) in_cur = read_cur = 0;
    buf[in_cur++] = b;
}

/* --- MIDI to LambdaDrum ------------------------------------------------- */

static uint8_t midi_drum, midi_status, midi_data[2], midi_n, midi_rr;

void ls4_midi_to_drum(int on)
{
    midi_drum = on ? 1u : 0u;
    midi_n = 0;
    midi_rr = 0;
    /*  Open every voice. Nothing else configures the count in monitor mode
        -- the drum command groups do it and this is not one of them -- so it
        kept lambdadrum.c's file-scope default of four, while the round robin
        below counted to LD_MAX_VOICES. Notes landing on voices 4 to 7 were
        rejected by trigger()'s `v >= n_voices` and vanished without a sound:
        four notes played, four were dropped, and it repeated, independent of
        how fast they arrived. Four was LambdaSpeak 3's EEPROM-bandwidth
        limit, not a musical one, and this card has eight. */
    if (on) ld_set_voices(LD_MAX_VOICES);
}

static void midi_byte(uint8_t b)
{
    if (b & 0x80u) {                       /* status byte */
        if (b >= 0xF8u) return;            /* realtime, no data follows  */
        midi_status = b;
        midi_n = 0;
        return;
    }
    if (!midi_status) return;
    midi_data[midi_n++] = b;
    if (midi_n < 2) return;
    midi_n = 0;

    /* Note-on with velocity 0 is a note-off, which is most of what
       keyboards actually send. Samples are one-shot, so a note-off has
       nothing to do. */
    if ((midi_status & 0xF0u) == 0x90u && midi_data[1]) {
        ld_trigger_note(midi_rr, (unsigned)(midi_status & 0x0Fu),
                        midi_data[0], midi_data[1] << 1);
        /* Modulo the voices that are actually live, not the maximum: a
           round robin that runs past the allocator's limit drops notes
           silently, which is what it did. */
        {
            const unsigned nv = ld_voices() ? ld_voices() : 1u;
            midi_rr = (uint8_t)((midi_rr + 1u) % nv);
        }
    }
}

/*  The LED bar during MIDI.
 *
 *  Nothing audible passes through the card in the MIDI modes -- the bytes go
 *  straight out of the UART -- so the level meter, which is fed from the
 *  mixer, sits dark through an entire song. Watching note-ons go past and
 *  pulsing the meter from the velocity gives the bar back, and the decay in
 *  ls4_leds_tick() turns a series of pulses into the rhythm.
 *
 *  Separate parser state per direction, because out and in interleave and
 *  MIDI running status is per stream: sharing one would let an incoming
 *  status byte change how an outgoing data byte is read.
 *
 *  Velocity shifted up by 8 spans the meter's thresholds (600 to 26000), so
 *  a soft note lights two or three segments and a hard one lights all five.
 */
void ls4_midi_meter(uint8_t b, int incoming)
{
    static uint8_t st[2], n[2];
    const unsigned d = incoming ? 1u : 0u;

    if (b & 0x80u) {                    /* status */
        if (b < 0xF8u) { st[d] = b; n[d] = 0; }
        return;                         /* realtime does not disturb a stream */
    }
    if (!st[d]) return;                 /* data with no status yet */
    if (n[d] == 0u) { n[d] = 1u; return; }      /* the note number */
    n[d] = 0u;                                   /* this is the velocity */
    if ((st[d] & 0xF0u) == 0x90u && b)
        ls4_leds_level((int16_t)((unsigned)b << 8));
}

/* --- the CPC side ------------------------------------------------------- */

static void command(uint8_t c)
{
    switch (c) {
    case 1:  arg_want = 1; cmd = 1; return;        /* read x, transmit it   */
    case 2:                                        /* flush the buffer      */
        for (unsigned i = 0; i < in_cur; i++) ls4_serial_write(buf[i]);
        in_cur = read_cur = 0;
        return;
    case 3:  reply((uint8_t)(in_cur & 0xFFu));       return;
    case 4:  reply((uint8_t)(in_cur >> 8));          return;
    case 5:  reply(in_cur >= LS4_SER_BUF);           return;
    case 6:  in_cur = read_cur = 0;                  return;
    case 7:  reply(read_cur < in_cur);               return;
    case 8:  reply(read_cur < in_cur ? buf[read_cur] : 0); return;
    case 9:  reply(read_cur < in_cur ? buf[read_cur++] : 0); return;
    /* Monitor mode at MIDI baud is a sampler: there is no command for that
       because none is free, and none is needed -- asking for realtime
       pass-through at 31250 says plainly enough what the port is for. At any
       other rate it stays an ordinary serial monitor. */
    case 10: monitor = 1; monitor_tx = 0; ls4_midi_to_drum(cfg_baud == 6u); return;
    case 11: arg_want = 2; cmd = 11;                 return;
    case 12: read_cur = 0;                           return;
    case 13: read_cur = in_cur ? in_cur - 1u : 0u;   return;
    case 14: reply(direct_mode);                     return;
    case 16: direct_mode = 1;                        return;
    case 17: direct_mode = 0;                        return;
    case 20: left = 1;                               return;
    case 30: case 31: case 32: case 33:
        arg_want = 1; cmd = c;                       return;
    case 50: monitor = 1; monitor_tx = 1; ls4_midi_to_drum(cfg_baud == 6u); return;
    default: return;                                 /* &C3, &F2 and the rest */
    }
}

static void argument(uint8_t b)
{
    arg[arg_n++] = b;
    if (arg_n < arg_want) return;
    arg_want = arg_n = 0;

    switch (cmd) {
    case 1:  ls4_serial_write(b);                       break;
    case 11: read_cur = (unsigned)arg[0] + 256u * arg[1];
             if (read_cur > LS4_SER_BUF) read_cur = LS4_SER_BUF;
             break;
    case 30:
        cfg_baud = b > 15u ? 2u : b;
        apply_config();
        if (monitor) ls4_midi_to_drum(cfg_baud == 6u);
        break;
    case 31: cfg_width  = (b >= 5u && b <= 8u) ? b : 8u; apply_config(); break;
    case 32: cfg_parity = b <= 2u ? b : 0u;              apply_config(); break;
    /* LambdaSpeak 3 has this pair the wrong way round -- asking for one stop
       bit set USBS0, which is two, and its own comments say so. Straight
       here. */
    case 33: cfg_stop   = (b == 2u) ? 2u : 1u;           apply_config(); break;
    default: break;
    }
}

void ls4_serialmode_write(uint8_t b)
{
    if (arg_want) { argument(b); return; }

    if (esc) {
        esc = 0;
        if (b == 0xFFu) { tx(0xFFu); return; }   /* &FF &FF is a literal 255 */
        command(b);
        return;
    }
    if (b == 0xFFu) { esc = 1; return; }

    /*  &FF 10 is receive-only monitor mode, so the CPC has nothing to send
        and a write means "hand me the next byte you took". &FF 50 monitors
        both directions, where a write has to reach the wire, so there the
        CPC fetches with &FF 9 instead. LambdaSpeak 3 draws the line in the
        same place -- MIDIMON.BAS uses &FF 10 and writes to fetch. */
    if (monitor && !monitor_tx) {
        reply(read_cur < in_cur ? buf[read_cur++] : 0u);
        return;
    }

    tx(b);
}

uint8_t ls4_serialmode_status(void)
{
    if (reply_stage == 1) return reply_val;
    if (reply_stage == 2) return 0;

    /*  Monitor mode answers 1 while a received byte is waiting, which is
        what MIDIMON.BAS polls for:

            .innerloop  call ina / cp 1 / jr nz,innerloop
                        call outa          ; any write means "hand it over"
                        call ina           ; and here it is

        The write is the fetch, so this has to stay a pure report -- see
        ls4_serialmode_read_event(). */
    if (monitor && read_cur < in_cur) return 1;

    return LS4_SER_READY;
}

void ls4_serialmode_read_event(void)
{
    if      (reply_stage == 1) reply_stage = 2;
    else if (reply_stage == 2) reply_stage = 0;
}

int ls4_serialmode_read_pending(void) { return reply_stage != 0; }

void ls4_serialmode_poll(void)
{
    uint8_t b;
    while (ls4_serial_read(&b)) {
        if (cfg_baud == 6u) ls4_midi_meter(b, 1);
        if (midi_drum) midi_byte(b);
        /* In monitor mode received bytes are the point, so they are still
           buffered for the CPC to read; the mode only means the CPC is not
           expected to be driving the transmit side. */
        store_rx(b);
    }
}
