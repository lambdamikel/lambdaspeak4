/* LambdaSpeak 4, GPL-3. */
#include "ls4_proto.h"
#include "sp0256_speak.h"
#include "nrl.h"
#include "allophone_map.h"
#include "lambdadrum.h"
#include "playcity.h"
#include "ls4_rtc.h"
#include "ls4_serial.h"
#include "rom_emu.h"
#include "ls4_serial_mode.h"
#include "ls4_leds.h"
#include <stdio.h>
#include <string.h>

/* Weak so the host harness can capture samples instead of driving hardware. */
__attribute__((weak)) void ls4_audio_sample(uint8_t level) { (void)level; }
__attribute__((weak)) int  ls4_speak_line(const char *t) { (void)t; return 1; }
__attribute__((weak)) void ls4_speak_stop(void) { }
__attribute__((weak)) int  ls4_speak_idle(void) { return 1; }

/* Text arriving a byte at a time from the CPC, spoken on CR or on &DE. */
#define TEXT_MAX 200
static char text_buf[TEXT_MAX + 1];
static int  text_len;

/* Allophones arriving the same way in the &ED / &EC modes. They are held
   rather than spoken one at a time, because DECtalk needs the whole word to
   coarticulate it -- speaking each allophone alone is what made LambdaSpeak
   3's emulation modes sound clipped. */
#define ALLO_MAX 200
static uint8_t allo_buf[ALLO_MAX];
static int     allo_len;

/* Nothing new for this long means the utterance is over. LambdaSpeak 3 calls
   this the flush delay and makes it configurable; 120 ms is its default. */
static uint32_t last_write_ms;
static int      allo_dirty;      /* a write happened since the last tick */

/*  FULL: every allophone held to the length the chip would have held it.
 *
 *  Measured against the native engine on "ROLAND IN SPACE", fifteen
 *  allophones:
 *
 *      NONE  0.98 s     DECtalk inventing its own durations
 *      FULL  1.79 s     the chip's durations, supplied per phoneme
 *      real  1.67 s     the SP0256's own tms values, summed
 *
 *  So NONE runs about 40% fast and FULL lands within 7% of the part. That is
 *  what Mike heard as "proudly" and "Roland in Space" speeding up
 *  ridiculously while "Amsoft and Jimsoft" sounded normal -- it is per-word,
 *  because how wrong DECtalk's guess is depends on which allophones the word
 *  is built from.
 *
 *  LambdaSpeak 3 supplied no durations and still sounded right, which is why
 *  this started out copying it. Its DECtalk is the Epson S1V30120, whose
 *  default phoneme durations evidently sit closer to the SP0256's; ours does
 *  not, so it has to be told. Keeping LS3's *spacing* mattered and keeping
 *  its lack of durations did not.
 *
 *  NONE and PAUSES are still on 'v'. NONE is LS3 byte for byte, for
 *  comparing against a card that is sitting next to you. */
static ls4_allo_timing_t allo_timing = LS4_ALLO_TIMING_FULL;

/* --- LambdaSpeak 3's settable parameters, the &8x-&Bx groups -------------
   The low nibble is the value and 0 selects the documented default. */
static uint8_t set_voice   = 1;    /* 1..9                                */
static uint8_t set_volume  = 13;   /* 1..14                               */
static uint8_t set_rate_x  = 9;    /* words/min = 15 + 25x                */
static uint8_t set_flush_x = 10;   /* flush delay ms = 10 + 10x           */
static uint8_t set_lang;           /* 0 English (&E7), 1 Spanish (&E6)    */

/* DECtalk names its voices by letter. LambdaSpeak 3 emitted "[:n%d]" with a
   digit, which DECtalk does not recognise -- it reads the command out loud
   instead of obeying it, turning every utterance into "colon en zero...".
   Measured: "[:n0]test" runs 2.31 s against 0.73 s for "[:np]test".

   In LambdaSpeak 3's order, which is its chip's: &Bn picked the S1V30120's
   voice n-1, and that chip numbers them 0 Paul, 1 Harry, 4 Dennis, 8 Wendy
   (Message Protocol Specification, figure 15) -- the others "reserved" there,
   and 2 Betty, 3 Ursula, 5 Kit, 6 Frank, 7 Rita on Parallax's Emic 2, the
   same chip. This was DECtalk's own order, p b h f d k u r w, until
   2026-11-05, so &B2 gave Betty where LambdaSpeak 3 gave Harry: The Wrath of
   the MCPC's MCPC spoke as a woman, and its Bit as Frank, not Ursula. */
static const char voice_letter[] = "phbudkfrw";

static uint32_t flush_delay_ms(void) { return 10u + 10u * set_flush_x; }
static unsigned speak_rate_wpm(void) { return 15u + 25u * set_rate_x; }

/* LambdaSpeak's volume is 1..14, DECtalk's [:volume set] is 0..100, and
   passing one straight into the other is a 15 dB mistake.
 *
 * The default of 13 was being sent as "13", which DECtalk heard as 13 per
 * cent: measured against the native engine, an utterance at [:volume set
 * 13] comes out at an rms of 771 against 4572 with no prefix at all, and a
 * peak of 4272 out of 32767. That is faint, and it is also *noisy*, because
 * a peak of 4272 leaves about five usable bits of the 8-bit PWM.
 *
 * It presented as "the startup announcement is clear but everything the CPC
 * asks for is faint and gritty", which is exactly right: the boot greeting
 * calls dectalk_say() directly and never goes through this prefix.
 *
 * Scaled so 14 is full and the default 13 lands at 92. */
static unsigned speak_volume_pct(void)
{
    unsigned v = set_volume ? set_volume : 13u;
    if (v > 14u) v = 14u;
    return (v * 100u) / 14u;
}

/* Voice, rate and volume are carried on every utterance rather than being
   set once, because DECtalk is reset between lines. */
static int settings_prefix(char *out, size_t cap)
{
    return snprintf(out, cap, "[:n%c][:rate %u][:volume set %u]",
                    voice_letter[(set_voice - 1u) % (sizeof voice_letter - 1u)],
                    speak_rate_wpm(), speak_volume_pct());
}


/* &DB and &DA take three and four following bytes. */
static uint8_t param_want, param_n, param_buf[4], param_for;

/* Sample upload (&FE, &F9) and download (&F7). The CPC sends a start page and
   a page count, then that many pages of raw bytes -- no zero separators here,
   because the payload has to be able to contain any value. */
static uint8_t  up_stage;          /* 0 idle, 1 want start, 2 want count, 3 data */
static uint8_t  up_start, up_pages, up_test;
static uint32_t up_off, up_end;
static uint8_t  up_buf[LD_PAGE_BYTES];
static unsigned up_fill;

/*  The NRL rules, turning typed English into SP0256 allophones.
 *
 *  These are NRL Report 7948 (Elovitz, Johnson, McHugh and Shore, 1976), a US
 *  Government work, reimplemented in nrl.c from the report's own notation.
 *  Amstrad's 1985 expression of the same rules -- the SSA-1 driver's |SAY --
 *  is a relocatable Z80 blob that is not ours to pass on, which is why every
 *  program wanting letter-to-sound on a CPC has had to extract it from a
 *  driver the user owns. A card that already holds a clean implementation can
 *  simply be asked instead.
 *
 *  Two commands, because a caller may want either answer:
 *    &E8  speak it   -- the allophones go straight to the synthesiser
 *    &E9  hand it back -- the allophones are read back, count first, so the
 *                       caller can do something else with them as well. The
 *                       vector head needs this one: it drives the mouth
 *                       shapes off the allophones, not off the sound.  */
static uint8_t  nrl_pending;       /* 0 none, 1 speak it, 2 hand it back */
#define NRL_SYNC 0xAAu             /* no status byte can be this          */
static uint8_t  nrl_out[2 + 255];  /* sync, count, then the allophones    */

static uint32_t dl_off, dl_end;    /* download in progress, read back at &FBEE */

/*  Bumped every time a stream is started, so the bus layer can tell "more of
 *  the same stream" from "a different stream starting".
 *
 *  It has to, because a stream's bytes are queued AHEAD of the reader -- four
 *  deep in the PIO's TX FIFO, which is the whole reason a read cannot starve.
 *  If a caller stops reading one byte early, that byte stays queued, and the
 *  next stream's bytes line up behind it: every read then hands back the
 *  previous stream's data. One byte of slack turns into a permanent
 *  one-behind pipeline.
 *
 *  Which is what RTC.BAS showed. Its eight getters came back rotated by one,
 *  so the time read as temperature:hours:minutes -- 21:18:12 with the clock
 *  at 18:13 and the room at 21 degrees. Each getter was being served the
 *  stream built for the command before it.
 *
 *  Clearing the FIFO on a transition into a sequence was not enough: that
 *  fires only when nothing was pending, and here the previous stream never
 *  finished, so it was pending the whole time.  */
static uint32_t dl_gen;

/*  MIDI IN. The Ultimate MIDI Card buffers incoming bytes and offers them
    through the port pair: &FBFE answers 1 while a byte is waiting and 0 when
    none is, and a read of &FBEE hands the oldest byte over and drops it.
    That is the same read-triggered handshake a download uses -- the bus cycle
    advances the cursor, not a timer on either side -- so it is kept here
    beside it rather than in the serial layer, which has a protocol of its own
    wrapped around the UART and none of it applies to MIDI.

    128 bytes is 41 ms of a saturated MIDI cable, against a main loop that
    comes round every few microseconds. A full buffer drops the byte, as the
    original does: MIDI has no flow control to push back with. */
#define MIDI_IN_BUF 128
static uint8_t  midi_in_buf[MIDI_IN_BUF];
static unsigned midi_in_w, midi_in_r;

static int     midi_in_avail(void) { return midi_in_w != midi_in_r; }
static uint8_t midi_in_peek(void)
{
    return midi_in_avail() ? midi_in_buf[midi_in_r] : 0u;
}
static void midi_in_advance(void)
{
    if (midi_in_avail()) midi_in_r = (midi_in_r + 1u) % MIDI_IN_BUF;
}
static void midi_in_store(uint8_t b)
{
    const unsigned n = (midi_in_w + 1u) % MIDI_IN_BUF;
    if (n == midi_in_r) return;                 /* full: drop it */
    midi_in_buf[midi_in_w] = b;
    midi_in_w = n;
}
/*  Where that download streams from. It used to be the drum store and nothing
    else; |SAYSPO hands back a list of allophones the same way, through the
    same read-triggered handshake, so the source became a pointer. */
static const uint8_t *dl_src;

static ls4_mode_t mode;
static ls4_mode_t mode_before_led;
static uint8_t    led_byte;

/* EPS SPO AM DK SSA1, exactly as LambdaSpeak 3's leds.txt tabulates them,
   so the bar reads the same on both boards. */
static uint8_t mode_leds(ls4_mode_t m)
{
    switch (m) {
    case LS4_MODE_EPSON:      return 0x13;   /* 10011 */
    case LS4_MODE_DECTALK:    return 0x10;   /* 10000 */
    case LS4_MODE_SSA1_EMU:   return 0x11;   /* 10001 */
    case LS4_MODE_DK_EMU:     return 0x12;   /* 10010 */
    case LS4_MODE_SSA1_SP0:   return 0x09;   /* 01001 */
    case LS4_MODE_DK_SP0:     return 0x0A;   /* 01010 */
    case LS4_MODE_AMDRUM:     return 0x04;   /* 00100 */
    case LS4_MODE_LAMBDADRUM: return 0x0F;   /* 01111, as "eeprom pcm play" */
    case LS4_MODE_SERIAL:     return 0x00;   /* 00000 */
    default:                  return 0x10;
    }
}


/* --- getters -------------------------------------------------------------
   A getter does not answer on the next read. LambdaSpeak 3 puts 0 on the bus
   while it works, then the value, then 255 as a synchronisation byte, then 0,
   then the mode's normal ready byte. Software watches for the 255 and takes
   the value it saw immediately before it, because no clock register can be
   255. Each step is held for the getter delay: &E4 20 ms, &E0 50 us, &E5
   10 us. This clock is in milliseconds, so both fast settings advance once
   per read instead, which is the same thing from the CPC's side. */
typedef enum { GET_IDLE = 0, GET_BUSY, GET_VALUE, GET_SYNC, GET_ZERO } get_state_t;
static get_state_t get_state;
static uint8_t     get_value;
/* Retained so the delay commands stay legal, but no longer consulted: with
   reads driving the sequence there is nothing to wait for. Exactly the
   obsolescence TFM predicted. */
static uint32_t    get_delay_ms = 20;
static uint8_t     handshake;             /* &C7: one read, one value      */
static uint8_t     midi_esc;              /* an &FF went out; 20 or &20 leaves */
static uint8_t     erase_verify;          /* &F5 asked; say so when it is done */
static uint8_t     rom_refused;           /* |ROMUP aimed at the live slot    */
static uint32_t    now_ms;                /* latched by ls4_proto_tick      */
static uint8_t     ff_fresh;              /* an &FF reset; is a 20 next?     */
static uint8_t     confirmations = 1;     /* &E9 on, &E8 off: LambdaSpeak 3's */
static uint32_t    ff_ms;                 /*   and when it came              */

static uint8_t get_buf[4];

/*  Start a getter.
 *
 *  The whole reply is known the instant this is called -- 0, the value, 255,
 *  0, which is what the handshake above specifies -- so there is no reason to
 *  serve it a byte at a time out of the main loop, and every reason not to.
 *  Stepping it per read made each byte depend on the loop coming round again
 *  before the CPC's next IN, and the CPC wins that: a starved read serves the
 *  address, &EE, which is 238. That is exactly what Mike saw --
 *  "time: 32 : 238 : 238", "date is 20 238 - 238 - 238", a value sometimes
 *  right and sometimes not, and sometimes no 255 at all because the sentinel
 *  itself was the byte that got eaten.
 *
 *  So it goes to the stream instead, the same one the &E9 reply uses: the
 *  bytes are queued ahead of the reader in a FIFO four deep, fed by DMA, and
 *  a read cannot starve while there is anything left to serve. Five attempts
 *  went into making the stepped version keep up before it was clear that
 *  keeping up was the wrong goal.
 *
 *  &C7 keeps the old mechanism. It answers one read with one value and has no
 *  sequence to lose, and the FIFO is filled with copies of that value, so it
 *  cannot starve either.  */
/*  Weak, because only the firmware has PCM hardware; the host builds link
    against this empty one. */
__attribute__((weak)) void ls4_pcm_test(void) { }

/*  Weak for the same reason: the activity LEDs hang off a pin the bus layer
    owns, and the host tests link this file without it. */
__attribute__((weak)) void ls4_act_leds(int on) { (void)on; }

/*  The flash disc library lives in the firmware; the host harnesses that build
 *  this file have none, and say so with 8, FD_NOLIB. */
__attribute__((weak)) uint8_t ls4_flashdisc_cmd(uint8_t sub, uint8_t n)
{ (void)sub; (void)n; return 8u; }
__attribute__((weak)) uint8_t ls4_flashdisc_status(void) { return 8u; }

/*  How many getters have been set up. The flash disc library holds a sector
 *  write back for a moment after each one, so the CPC is not left waiting on
 *  a reply the main loop is too busy to serve. */
static uint32_t getter_gen;
uint32_t ls4_proto_getter_gen(void) { return getter_gen; }

/*  LambdaSpeak 3's fast getters (&E5/&E0) and FutureOS.
 *
 *  FutureOS reads the LS3 clock with `out getter : ld a,(bc) : in d,(c)` --
 *  the reply taken by the very next IN, 2-3 us after the OUT -- and then
 *  waits for status &20 or &80 before the next getter (ROM A &DF30, &DF80).
 *  It switches the fast getters on first (&E5 at |OS). This card's main loop
 *  takes about 11 us a pass, so a getter answered there is always too late:
 *  FutureOS took a stale byte as the reply, saw "ready" at once, and wrote
 *  the next getter -- `Wd9 Wd8 fbee*10` in the protocol log.
 *
 *  So for the clock's getters, &D2-&D9, with the fast getters on, the bus
 *  interrupt puts the value in &FBEE's FIFO itself, from the reading
 *  ls4_rtc_tick() keeps (cpc_bus.c). ls4_proto_fast_getters() tells it when
 *  such a byte would be read as a command, and ls4_bus_fast_getter_taken()
 *  tells this file that one was answered, so it does not answer again --
 *  its 0, v, 255, 0 would replace the value before the CPC read it.
 *
 *  LSAI's own getters are untouched: its ROM sends &E4 at init, and the
 *  long form is what it reads. */
__attribute__((weak)) int ls4_bus_fast_getter_taken(void) { return 0; }

int ls4_proto_fast_getters(void)
{
    if (get_delay_ms || handshake || param_want || up_stage || nrl_pending)
        return 0;
    switch (mode) {
    case LS4_MODE_ECHO: case LS4_MODE_MIDI: case LS4_MODE_LED:
    case LS4_MODE_SERIAL: case LS4_MODE_DRUM_ARM: case LS4_MODE_LAMBDADRUM:
        return 0;
    default:
        return 1;
    }
}

static void getter(uint8_t v)
{
    getter_gen++;
    get_value = v;
    if (handshake) { get_state = GET_BUSY; return; }
    get_buf[0] = 0u;
    get_buf[1] = v;
    get_buf[2] = 255u;
    get_buf[3] = 0u;
    dl_src    = get_buf;
    dl_off    = 0u;
    dl_end    = sizeof get_buf;
    dl_gen++;
    get_state = GET_IDLE;
}

/* Speaks a sentence the device generated itself -- a clock reading, a mode
   announcement -- rather than text the CPC sent. */
/*  Speak one of the card's own messages, whatever the mode.
 *
 *  These are LambdaSpeak 3's "confirmations", and &E8 turns them off as it
 *  did there -- nearly every program for it starts with &FF, &E8. Answers
 *  the CPC asked for (|SAYTIME and the like) go through say_always(). */
static void say_always(const char *text)
{
    char line[64 + 160];
    int  n = settings_prefix(line, sizeof line);
    snprintf(line + n, sizeof line - (size_t)n, "%s", text);
    ls4_speak_line(line);
}

static void say(const char *text)
{
    if (confirmations) say_always(text);
}

static void upload_flush(void)
{
    if (!up_fill) return;
    if (up_test == 3) {
        /* Refused means the slot is the one being executed from; the bytes
           are still counted so the protocol stays in step. */
        if (!rom_refused) ld_rom_write(up_start, up_off, up_buf, up_fill);
    } else {
        ld_store_write(up_off, up_buf, up_fill);
    }
    up_off += up_fill;
    up_fill = 0;
}

static void upload_end(void)
{
    upload_flush();
    up_stage = 0;
    if (up_test == 3) {                /* a ROM upload has nothing to play */
        if (rom_refused) {
            rom_refused = 0;
            say("That is the slot I am running from. Nothing was written.");
        }
        return;
    }
    /* &FE plays back what just arrived; &F9 is the same upload without it. */
    if (up_test) {
        ld_set_voices(1);
        ld_trigger_hz(0, up_start, up_pages, 128);   /* 16 kHz */
    }
}

static void say_rtc(int (*render)(char *, unsigned))
{
    char sentence[160];
    if (render(sentence, sizeof sentence)) say_always(sentence);
    else say_always("No clock is fitted.");
}

/* LambdaDrum's parameter parser. Every parameter byte is preceded by a 0,
   which is what lets a parameter take any value 0-255 without colliding with
   the control-byte space -- 255 is a legal channel number, meaning "leave the
   mode". The cost is that no parameter can itself be 0, which is why page 0
   cannot hold samples. Reproduced from LambdaSpeak 3 exactly. */
typedef enum { DRUM_LEGACY, DRUM_HZ, DRUM_NOTE } drum_kind_t;
static drum_kind_t drum_kind;
static drum_kind_t pending_drum_kind;   /* while &C0/&C1 awaits its count */
static unsigned    drum_channels;
static int         drum_last_was_zero;
static uint8_t     drum_p[4];      /* channel, startPage, nPages, speed  */
static int         drum_n;         /* how many of those are filled       */

/* Defined below, next to the other mode machinery; declared here because the
   drum parser's escape has to be able to leave the mode. */
static void enter(ls4_mode_t m);

static void drum_enter(drum_kind_t k, unsigned channels)
{
    drum_kind          = k;
    drum_channels      = channels;
    drum_last_was_zero = 0;
    drum_n             = 0;
    ld_set_voices(channels);
    ld_stop_all();
    mode = LS4_MODE_LAMBDADRUM;
}

static void drum_fire(void)
{
    unsigned ch = drum_p[0];

    /* Channel 8 fires an SP0256 allophone instead of a voice; the allophone
       is the byte that would have been the start page. LambdaSpeak 3 still
       consumes all four parameters for it, so this does too.

       Only in the four-channel modes, where 8 cannot be a voice number. Note
       mode has eight voices, so there 8 means voice 8 and the escape is
       dropped -- an allophone can be fired from any other mode. */
    /*  Channels 9 and 10 do not fire anything: they DEFINE a sample.
     *
     *  Note mode cannot work from page numbers alone -- it needs each
     *  sample's native rate and root note to work out what to resample by --
     *  and until now the only thing that could supply those was the
     *  firmware's own console. So a CPC could upload PCM with |PCMUP and then
     *  had no way to say what it had uploaded: ld_trigger_note() found
     *  n_pages 0 and returned without a sound. The store kept the data and
     *  nothing described it, which is the same gap that once made note mode
     *  report an empty table after a reset.
     *
     *  It takes two hits because a hit is exactly four parameters and a
     *  definition needs five values. No new control byte is spent on it, and
     *  none was available: every byte this card does not use is one
     *  LambdaSpeak 3 does. A channel above the voice count was already
     *  dropped by the parser's own channel check, so nothing that worked
     *  before can notice -- and that check had to be told about these two,
     *  which is what made the first version of this store nothing.
     *
     *      0,9, 0,sample, 0,page,     0,pages      -- where it lives
     *      0,10,0,sample, 0,rate/125, 0,root note  -- what it sounds like
     *
     *  Both are 1-based in the sample number, like every other parameter on
     *  this wire, because 0 is the separator. The rate is in the same
     *  Hz/125 units as |DRUMHZ, so 128 is 16 kHz -- the rate LambdaSpeak 3's
     *  EEPROM saturated at and therefore the rate its sample disks use.  */
    if (ch == 9 || ch == 10) {
        ld_sample_t s = { 0, 0, 0, 0 };
        const unsigned i = (unsigned)drum_p[1] - 1u;

        if (drum_p[1] == 0 || i >= LD_MAX_SAMPLES) return;
        ld_table_get(i, &s);               /* keep the half we are not setting */
        if (ch == 9) {
            s.start_page = drum_p[2];
            s.n_pages    = drum_p[3];
        } else {
            s.native_rate = (uint16_t)drum_p[2] * 125u;
            s.root_note   = drum_p[3];
        }
        ld_table_set(i, &s, NULL);
        /*  Saved on the pitch half, which is the one that completes a
            definition -- a sample with geometry and no rate still will not
            play, so there is nothing worth a flash erase until then. */
        if (ch == 10) ld_table_save();
        return;
    }

    if (ch == 8 && drum_kind != DRUM_NOTE) {
        sp0256_speak_push(drum_p[1] & 0x3F);
        return;
    }

    switch (drum_kind) {
    case DRUM_LEGACY: ld_trigger_legacy(ch - 1, drum_p[1], drum_p[2], drum_p[3]); break;
    case DRUM_HZ:     ld_trigger_hz    (ch - 1, drum_p[1], drum_p[2], drum_p[3]); break;
    /* The sample number is 1-based on the wire, like the channel number: a
       parameter can never be 0, because 0 is the separator. That is the same
       reason page 0 cannot hold samples in the legacy modes. */
    case DRUM_NOTE:   ld_trigger_note  (ch - 1, drum_p[1] - 1u, drum_p[2], drum_p[3]); break;
    }
}

/* Returns 1 if the byte was consumed by the drum parser. */
static int drum_write(uint8_t b)
{
    if (b == 0) { drum_last_was_zero = 1; return 1; }
    if (!drum_last_was_zero) {
        /*  A byte with no 0 in front of it cannot be a parameter, so LS3
            discarded it. Here the mode selectors are let through instead,
            because otherwise there is no way to change drum mode at all:
            every byte is a parameter, &C0 and &C1 included, and the one
            documented escape -- channel 255 -- called ls4_proto_reset(),
            which deselected a card-served ROM (until 2026-11-05) and took
            the CPC with it.
            
            That is why HIT.BAS could only ever use one drum mode per CPC
            reset: the first selector worked and every later one vanished, so
            |DRUMHZ's page/pages/rate kept being read as note mode's
            sample/note/velocity -- note 6 against root 60, four and a half
            octaves down, which is the faint rumble Mike heard.
            
            Discarding these was never useful: well-behaved software does not
            send a stray byte, so nothing that worked before can notice. */
        /*  Every one of them, not a hand-picked list.
         *
         *  The list was the mode selectors and the speech modes, which fixed
         *  HIT.BAS and left everything else swallowed: |PCMERASE, |PCMUP,
         *  |PCMGET, |PCMPLAY's own &C0, the clock, |VERSION, |MODE. Mike hit
         *  it from the other end -- "pcmerase followed by pcmplay,180,68,64
         *  still plays" -- because |PCMPLAY leaves the card in rate mode, so
         *  the &F8 after it never reached the dispatch at all. The erase was
         *  never asked for.
         *
         *  Letting all of them through is sound for the reason the selectors
         *  were: a parameter ALWAYS has its 0 in front of it, so a byte
         *  arriving without one cannot be a parameter -- it can only be a
         *  command, or noise from software that does not follow the protocol.
         *  LambdaSpeak 3 discarded both; there is nothing to be gained by
         *  discarding the first to be safe from the second. */
        return 0;                                 /* let the dispatch have it */
    }

    if (drum_n == 0) {
        /* Only a real channel, the SP0256 escape, a sample definition or the
           exit code is taken; anything else leaves the parser waiting,
           exactly as LS3 does.

           9 and 10 are not voices -- they define a sample, see drum_fire() --
           so they pass whatever the voice count is. This gate is what dropped
           them, not trigger()'s bounds check: a define sent with eight voices
           selected got this far and went no further, which is why the first
           version of |PCMDEF stored nothing at all. */
        int define = (b == 9 || b == 10);
        int escape = (drum_kind != DRUM_NOTE) && (b == 8);
        if (!((b >= 1 && b <= drum_channels) || define || escape || b == 255))
            return 1;
        /*  Channel 255 means "leave the mode", which is LambdaDrum's escape
            exactly as &FF 20 is serial mode's. It called the full reset,
            and that ended with ld_rom_select(ROM_NUM_NONE) -- so the
            documented way out of drum mode unplugged any card-served ROM
            that used it, which is why the LSAI ROM could not offer it.
            
            Leaving a mode should leave a mode. Entering SSA-1 stops the
            voices, re-initialises the speech core and restores the power-up
            mode, which is everything the reset did here bar the one thing
            that broke the caller. */
        if (b == 255) { ld_stop_all(); enter(LS4_MODE_SSA1_SP0); return 1; }
    }

    drum_p[drum_n++]   = b;
    drum_last_was_zero = 0;

    /* Always four parameters. Note mode's fourth is velocity, 1..255 -- it
       cannot be omitted or sent as 0, because the separator scheme reserves
       0 and the parser has no other way to know the command has ended. */
    if (drum_n == 4) { drum_fire(); drum_n = 0; }
    return 1;
}

int16_t ls4_proto_drum_sample(void) { return ld_next_sample(); }

static int mode_is_allo_emu(ls4_mode_t m)
{
    return m == LS4_MODE_SSA1_EMU || m == LS4_MODE_DK_EMU;
}

static void speak_allophones(void)
{
    /* "[:phone arpa speak on][" + body + "]" -- two DECtalk symbols and an
       optional <dddd> per allophone, so six characters each is ample. */
    char line[96 + ALLO_MAX * 8];
    int  n;

    if (!allo_len) return;
    n  = settings_prefix(line, sizeof line);
    /*  `[:dv pr 0]` sets the pitch range to zero, which is how this DECtalk
     *  is told not to apply sentence intonation.
     *
     *  It needs saying because it is the opposite of a text-to-speech
     *  default: a declarative sentence is supposed to fall at the end, and
     *  DECtalk duly does it. Measured here with the native engine on
     *  "r ow ll ae n d  ih n  s p ey sh": 120 119 117 116 117 115 114 107
     *  111 112 111 Hz, a steady drift down, against 122 122 121 121 124 122
     *  121 121 121 122 124 with the range zeroed. Mike heard it as a weird
     *  falling "downer" voice.
     *
     *  Flat is the faithful answer: a real SP0256 has no intonation
     *  whatever, measured at 108.9 Hz off his LambdaSpeak 3 with no
     *  variation and no decay. LS3 did not need to ask for this because its
     *  DECtalk is the Epson S1V30120, a different implementation with
     *  different prosody defaults -- which is what makes this a version
     *  difference rather than a regression.
     *
     *  Only the allophone path gets it. Text mode (&EE) wants its
     *  intonation, because there it is speaking sentences. */
    n += snprintf(line + n, sizeof line - (size_t)n,
                  "[:dv pr 0][:phone arpa speak on][");
    if (ls4_allo_to_dectalk(allo_buf, (size_t)allo_len,
                            line + n, sizeof line - (size_t)n - 2,
                            allo_timing) >= sizeof line - (size_t)n - 2) {
        allo_len = 0;            /* cannot be rendered at all; drop it */
        return;
    }
    strcat(line, "]");
    /*  Print the exact line, when asked. Guessing what the card built from
        what it sounds like does not converge -- four hypotheses were
        eliminated against the host engine before this existed, and none of
        them was it. ls4_proto_trace_line() is a no-op unless the console
        turns it on. */
    ls4_proto_trace_line(line);

    /*  Keep the allophones if DECtalk would not take the line.
     *
     *  ls4_speak_line() returns 0 when the speaker is busy, and that result
     *  was being ignored while allo_len was cleared regardless -- so a
     *  refused utterance was discarded along with everything in the buffer.
     *
     *  That is invisible for one phrase into an idle card, which is why
     *  DKSPEECH.ROM's |SAY always worked in &EC. It is fatal for a game:
     *  Roland in Space speaks over and over, so DECtalk is still busy with
     *  the previous batch, every line is refused, and 76 allophones went
     *  into the bin without a sound. Detection, the ports, the handshake and
     *  the priming were all correct and measurably so -- 76 writes, all
     *  primed inside 4 us -- which is what made this the last place to look.
     *
     *  Holding the buffer makes the next tick try again, and it also applies
     *  the right back-pressure: allo_len stays up, so the status reports
     *  "cannot accept" and the CPC waits instead of overrunning us. */
    if (ls4_speak_line(line)) allo_len = 0;
}

/*  The Epson parser, which LambdaSpeak 3's chip ran ahead of its TTS engine
 *  in &EF mode (S1V30120 Message Protocol Specification, 5.8.1.4): icons in
 *  the text that control the voice. ":-)X" selects voice X -- the chip's
 *  numbering, which is &Bx's minus one -- and becomes DECtalk's [:n], for
 *  the rest of that line. The others -- \/ and /\ pitch, >> and << rate,
 *  __ emphasis, ## whisper -- are dropped: the specification gives no step
 *  sizes, so rendering them would be a guess, and speaking them is wrong.
 *  The Wrath of the MCPC starts every line with one, ":-)1 End of line.",
 *  and this card read them out. */
static void epson_parse(const char *in, char *out, size_t cap)
{
    size_t o = 0;
    while (*in && o + 6 < cap) {
        if (in[0] == ':' && in[1] == '-' && in[2] == ')' && in[3] >= '0' && in[3] <= '9') {
            const unsigned v = (unsigned)(in[3] - '0');
            if (v < sizeof voice_letter - 1u) {      /* 9 is the chip's custom one */
                out[o++] = '['; out[o++] = ':'; out[o++] = 'n';
                out[o++] = voice_letter[v]; out[o++] = ']';
            }
            in += 4;
            continue;
        }
        if ((in[0] == '\\' && in[1] == '/') || (in[0] == '/' && in[1] == '\\') ||
            (in[0] == '>'  && in[1] == '>') || (in[0] == '<' && in[1] == '<')  ||
            (in[0] == '_'  && in[1] == '_') || (in[0] == '#' && in[1] == '#')) {
            in += 2;
            continue;
        }
        out[o++] = *in++;
    }
    out[o] = 0;
}

static void speak_buffered(void)
{
    char line[64 + TEXT_MAX + TEXT_MAX / 4 + 1];    /* ":-)X" grows by one */
    int  n;

    if (mode_is_allo_emu(mode)) { speak_allophones(); return; }
    if (!text_len) return;
    text_buf[text_len] = 0;
    n = settings_prefix(line, sizeof line);
    if (mode == LS4_MODE_EPSON)
        epson_parse(text_buf, line + n, sizeof line - (size_t)n);
    else
        snprintf(line + n, sizeof line - (size_t)n, "%s", text_buf);
    ls4_speak_line(line);
    text_len = 0;
}

void ls4_proto_reset(void)
{
    /* &E2, the authentic SSA-1: the allophone interface backed by the SP0256
       emulation, which is what a real SSA-1 had in it.

       LambdaSpeak 3 came up in &ED instead, the same interface backed by
       DECtalk, because that was the better voice available to it. The reason
       has gone: the SP0256 core here is the one validated on Perfect Paul ][,
       and software that drives an SSA-1 -- Roland in Space and the rest --
       cannot tell the two apart at the port, so nothing needs configuring
       first either way. Only the voice differs, and this is the right one.

       It also means the card's power-up mode needs no DECtalk at all, which
       matters for a build made without a DECtalkMini checkout.

       The one cost: a machine that came up sounding like LambdaSpeak 3 now
       comes up sounding like a 1985 SSA-1. That is the point, but it is a
       change in behaviour and not only in provenance. */
    mode = LS4_MODE_SSA1_SP0;
    ls4_leds_mode(mode_leds(mode));
    text_len = 0;
    allo_len = 0;
    allo_dirty = 0;
    drum_n = 0;
    drum_last_was_zero = 0;
    param_want = 0;
    up_stage = 0;
    up_fill = 0;
    handshake = 0;
    dl_off = dl_end = 0;
    dl_src = ld_store();
    midi_in_w = midi_in_r = 0;
    nrl_pending = 0;
    confirmations = 1;                  /* LambdaSpeak 3 restarted with them on */
    get_state = GET_IDLE;
    /* Deliberately not ld_rom_init(): the slot-to-ROM-number map is
       configuration held in flash, and the CPC can only act on it during
       its boot ROM walk. Clearing it on &FF would silently unplug the ROM
       until it was reassigned *and* the machine reset.

       And deliberately not ld_rom_select(ROM_NUM_NONE) either, which this
       ended with until 2026-11-05. Which ROM is selected is the CPC's
       state, written to &DFxx, and a peripheral reset on a real ROM board
       leaves it alone. Deselecting here pulled a card-served ROM out from
       under whatever RSX had sent the &FF -- |MIDIOFF sends &FF &20 in any
       mode, and leaving serial mode lands here too. A 464 survived it by
       luck: BASIC 1.0's bytes at the ROM's delay loop happen to be
       harmless, where MAME's 6128 ended in the cassette loader a third of
       the time. */
    ld_stop_all();
    sp0256_speak_init();
}

void ls4_proto_set_allo_timing(ls4_allo_timing_t t) { allo_timing = t; }

/* Overridden by the firmware; the host harness does not need it. */
__attribute__((weak)) void ls4_proto_trace_line(const char *line) { (void)line; }

/* The flush timer for &ED / &EC. This layer has no clock of its own, so the
   caller supplies one: a write only marks the buffer dirty, and the next
   tick stamps it with the current time. */
void ls4_proto_tick(uint32_t ms)
{
    now_ms = ms;

    /*  The deferred erase has landed, so now the store can be read back and
        the answer is worth something. */
    if (erase_verify && !ld_store_commit_pending()) {
        const uint8_t *st = ld_store();
        uint32_t i, bad = 0;
        for (i = 0; i < LD_STORE_BYTES; i++) if (st[i] != 0xFFu) bad++;
        erase_verify = 0;
        say(bad ? "The sample store did not erase cleanly."
                : "The sample store is erased.");
    }
    if (mode == LS4_MODE_SERIAL) ls4_serialmode_poll();
    if (mode == LS4_MODE_MIDI) {
        /* The UART's own FIFO is 32 deep and a MIDI byte takes 320 us, so a
           tick per millisecond has ten times the headroom it needs. */
        uint8_t b;
        while (ls4_serial_read(&b)) { ls4_midi_meter(b, 1); midi_in_store(b); }
    }
    if (allo_dirty) { last_write_ms = now_ms; allo_dirty = 0; return; }
    if (!mode_is_allo_emu(mode) || !allo_len) return;
    if ((uint32_t)(now_ms - last_write_ms) >= flush_delay_ms()) speak_allophones();
}

static void enter(ls4_mode_t m)
{
    /*  Selecting a speech mode has to GIVE you a working one.
     *
     *  This used to set the mode and the LED pattern and nothing else. So a
     *  card whose speech path had been left wedged -- by an Amdrum session, a
     *  drum kit, an aborted utterance -- stayed silent through |SSA1 and
     *  through |RESET, and only a power cycle brought it back. Mike hit that
     *  repeatedly with the vector head and with |SPO: "switching back to SSA1
     *  or RESET does not always bring back speech".
     *
     *  ls4_proto_reset() has always done this much. The trouble was that
     *  it also called ld_rom_select(ROM_NUM_NONE) (until 2026-11-05),
     *  which unplugs the ROM a
     *  card-served RSX is executing from -- so a ROM cannot ask for it, and
     *  |RESET sends &E2 instead. That made the one path a ROM can take the
     *  one path that did not recover anything.
     *
     *  Stopping the drum voices matters as much as the core: a voice left
     *  running holds the mixer busy, and `mode` alone says nothing about it. */
    if (m == LS4_MODE_SSA1_SP0 || m == LS4_MODE_DK_SP0 ||
        m == LS4_MODE_SSA1_EMU || m == LS4_MODE_DK_EMU) {
        ld_stop_all();
        sp0256_speak_init();
    }
    /*  And no half-read reply survives it. A getter or download the CPC
     *  never finished reading is abandoned: whatever asked has moved on, and
     *  a stream left pending owns the port -- ls4_proto_status_at() serves
     *  its next byte instead of the mode's status. A |LOADFLASHDISC wait
     *  left one like that, and Roland in Space then read an SSA-1 that was
     *  never idle, through |SSA1 and all. dl_gen moves so the bus layer
     *  throws away what was queued for it. */
    if (dl_off < dl_end) { dl_off = dl_end = 0; dl_gen++; }
    if (!handshake) get_state = GET_IDLE;
    mode = m;
    ls4_leds_mode(mode_leds(m));
}

/*  &F8FF: the CPC's peripheral reset.
 *
 *  The card is USB-powered, so it outlives the CPC -- and so does whatever
 *  state the last program left it in. Some states swallow every byte the ROM
 *  sends: &F0 and &C0/&C1 take the next byte as their argument, a half-sent
 *  command waits for parameters, an upload for its payload, |SPO/|PHON for a
 *  carriage return. Those belong to a program that has gone, and are cleared.
 *
 *  The MODES that swallow bytes -- MIDI, serial, echo -- are not left, not
 *  any more. From 2026-11-04 they were, because the MIDI tracker had left
 *  MIDI mode on and the next boot's &E4 went out of the MIDI port. But &F8FF
 *  is not only a reset: the firmware writes it when it starts a machine-code
 *  program for RUN" too (&05E9 and &061C in the 464's ROM, logged in MAME on
 *  2026-11-05). So |MIDI, RUN"TRACKER put the card back in SSA-1 SP0 before
 *  TRACKER had sent a note, and its MIDI came out as SP0256 noise, &C2 as
 *  the chime and &FA as LambdaDrum -- and Tab Composer 2.0 the same. Mike:
 *  "maybe the midi auto mode reset is not a good thing to have then... one
 *  can always hit the physical reset button of the card". |MIDIOFF leaves
 *  MIDI and serial mode, and the flash disc commands say so when they find
 *  the card in one.
 *
 *  NOT ls4_proto_reset(): it stops speech and the drums and forgets the
 *  mode, which is more than a CPC reset should cost (it also unplugged the
 *  ROMs until 2026-11-05, while AMSDOS was running its init out of one of
 *  them when it wrote &F8FF). NOT the speech modes, the
 *  drums or speech in progress either: PlayCity players write &F8FF mid-tune
 *  to reset the chips, and PCDTALK.BAS would lose DECtalk under it. Nor the
 *  &C7 handshake, which another ROM's init may have chosen a moment before.
 *
 *  Returns what it left, for the console, or NULL if there was nothing. */
const char *ls4_proto_cpc_reset(void)
{
    const char *left = NULL;

    switch (mode) {
    case LS4_MODE_LED:
    case LS4_MODE_DRUM_ARM:
        mode = mode_before_led;
        ls4_leds_mode(mode_leds(mode));
        left = "a command waiting for its byte";
        break;
    default:
        break;
    }
    if (param_want || up_stage || nrl_pending) {
        param_want = 0;
        up_stage = 0;
        up_fill = 0;
        if (nrl_pending) { nrl_pending = 0; text_len = 0; }
        if (!left) left = "a half-sent command";
    }
    /* A reply the CPC never finished reading belongs to a program that has
       gone. dl_gen moves so the bus layer throws away what it queued. */
    if (dl_off < dl_end) { dl_off = dl_end = 0; dl_gen++; }
    get_state = GET_IDLE;
    return left;
}

/*  What this card adds to LambdaSpeak 3's command set: &D0, x, argument.
 *
 *  These had control bytes of their own -- &E8, &E9, &EA, &C3, &C5, &C6 --
 *  which LambdaSpeak 3 had already given meanings, so its programs drove
 *  this card into |SPO collection or MIDI mode. LambdaSpeak 3 never sends
 *  &D0, so nothing here can be reached by accident. */
static void extension(uint8_t x, uint8_t arg)
{
    switch (x) {
    /*  Letter-to-sound, from the card's own clean NRL implementation: the
        text and a CR follow, and are said (SPO) or handed back (GETSPO). */
    case LS4_X_SPO:    text_len = 0; nrl_pending = 1; return;
    case LS4_X_GETSPO: text_len = 0; nrl_pending = 2; return;
    case LS4_X_MIDI:
        ls4_serial_open(31250u, 8u, 'N', 1u);
        midi_esc = 0;
        enter(LS4_MODE_MIDI);
        return;
    /*  PlayCity: everything else about it is written straight to its own
        ports at &F8xx/&F9xx and never comes through here; these two exist
        only because "is it on, and what clock is it at" has no port of its
        own to ask. */
    case LS4_X_PLAYCITY:
        if (arg == 2u) playcity_silence();
        else           playcity_enable(arg ? 1 : 0);
        return;
    case LS4_X_PC_STATUS: getter(playcity_status()); return;
    case LS4_X_ACTLED:    ls4_act_leds(arg != 0);    return;
    default:              return;
    }
}

/*  &C3, LambdaSpeak 3's |SPEAKMODE, in its words. A confirmation there, so
    &E8 silences it here too. */
static void say_mode(void)
{
    switch (mode) {
    case LS4_MODE_SSA1_SP0: say("S-S-A 1 vintage mode.");       return;
    case LS4_MODE_DK_SP0:   say("DeeKay Tronics vintage mode."); return;
    case LS4_MODE_SSA1_EMU: say("S-S-A 1 mode.");               return;
    case LS4_MODE_DK_EMU:   say("DeeKay Tronics mode.");        return;
    case LS4_MODE_DECTALK:  say("DecTalk mode.");               return;
    case LS4_MODE_EPSON:    say("Epson mode.");                 return;
    default:                return;   /* modes that take every byte as data */
    }
}

/*  How long after an &FF reset a 20 is still the second half of &FF 20.
 *
 *  &FF 20 is serial mode's way out, and |MIDIOFF sends it whatever mode the
 *  card is in, because it cannot ask -- a card in MIDI mode does not answer.
 *  In a speech mode the &FF resets and the 20 used to be spoken: allophone
 *  20, "ay". LambdaSpeak 3 never said it. Its &FF restarted the ATmega
 *  through a 15 ms watchdog, so whatever followed inside that was lost.
 *  This drops a 20 in the same window and nothing else: a 20 that comes
 *  later is speech, and so is any other byte. */
#define FF_DEAF_MS 15u

void ls4_proto_write(uint8_t b)
{
    if (ff_fresh) {
        ff_fresh = 0;
        if (b == 20u && (uint32_t)(now_ms - ff_ms) < FF_DEAF_MS) return;
    }

    if (mode == LS4_MODE_ECHO) {        /* &C4: every byte, until &FF */
        /*  &FF leaves, and leaving must not reset.
         *
         *  ls4_proto_reset() ended with ld_rom_select(ROM_NUM_NONE) until
         *  2026-11-05, which unplugs a card-served ROM and takes the CPC
         *  down with it. That is
         *  exactly the trap LambdaDrum's channel 255 had, and echo mode had
         *  it too: the documented way out of the mode was the one thing an
         *  RSX could not use, because |ECHO is reached from the ROM that
         *  would be unplugged. Found while answering "do we need echo?" --
         *  the honest answer being that it did not work from the ROM at all.
         *
         *  Leaving a mode should leave a mode, so this does what the drum
         *  escape does: stop, restore the speech path, power-up mode. */
        if (b == LS4_CB_RESET) {
            ls4_leds_echo(0);
            enter(LS4_MODE_SSA1_SP0);
            return;
        }
        ls4_leds_byte(b);
        return;
    }

    /*  Ultimate MIDI Card: every byte is a MIDI byte, with no escape.
     *
     *  That is the card this imitates. Michael's BluePillCPC "Ultimate MIDI
     *  Card" sits on the same two addresses as LambdaSpeak -- &FBEE for data,
     *  &FBFE for status -- and writes to &FBEE go out of the UART at 31250
     *  baud. TRACKER and the tablature composer drive it that way, pacing the
     *  bytes themselves: a MIDI byte owns the wire for 320 us and no FIFO
     *  changes that, so the caller waits and the card need only not drop any.
     *
     *  No single byte can escape the mode, because every one of 0..255 is
     *  legal MIDI -- &FF is System Reset. A SEQUENCE can, though, and this
     *  takes the same one serial mode uses: &FF &20.
     *
     *  Safe because System Reset carries no data. `FF 20` is not a legal
     *  thing for anything to send, so claiming it costs no real stream a
     *  byte, and the &FF still goes out -- resetting the devices on the wire
     *  is the right parting gesture anyway. Only the &20 is swallowed.
     *
     *  Without this, |MIDIOFF did not work: it sends exactly these two bytes
     *  and both went out of the UART, so the card stayed in MIDI mode. And
     *  because every later byte went out too, no getter could run -- which is
     *  why |MODE answered "12, Epson" from MIDI mode. One missing escape,
     *  two commands broken, and the mode report dressed the failure up as an
     *  answer. */
    if (mode == LS4_MODE_MIDI) {
        if (midi_esc) {
            midi_esc = 0;
            /*  20 is the way out of serial mode -- decimal, LambdaSpeak 3's
                `&FF 20`, which every program on the demo disc writes as
                255,20. &20 is what this escape was built for, because the
                ROM's |MIDIOFF sent `#20`: 32, which in serial mode is the
                parity command and swallows the next byte as its argument.
                So |MIDIOFF never left serial mode, and the next RSX's first
                byte vanished into the parity. The ROM now sends 20; both
                are taken here so an older ROM still gets out. */
            if (b == 20u || b == 0x20u) { enter(LS4_MODE_SSA1_SP0); return; }
        }
        if (b == 0xFFu) midi_esc = 1;
        ls4_midi_meter(b, 0);           /* and light the bar as it goes */
        ls4_serial_write(b);
        return;
    }

    if (mode == LS4_MODE_LED) {         /* &F0 consumes exactly one byte */
        led_byte = b;
        ls4_leds_byte(b);
        mode = mode_before_led;
        return;
    }

    /* An upload owns the port completely while it runs: the payload can
       contain any byte, including what would otherwise be control bytes. */
    /*  Collecting a line for the rules.
     *
     *  Up here with the other states that swallow every byte, and that
     *  placement is the whole trick. It sat below, with the mode dispatch,
     *  and never saw a character: in an SP0256 mode every byte under 128 is
     *  an allophone, so "HELLO" was spoken as five allophones and the rules
     *  were handed an empty line. The symptom was a reply of 127 bytes all
     *  reading BB2 -- which is &7F and &3F, the status byte, because no
     *  download had been set up at all.  */
    /*  A control byte ends a line that never got its CR, and is obeyed: the
        rules only read text, so nothing at &80 or above belongs to one. */
    if (nrl_pending && b >= 0x80u) { nrl_pending = 0; text_len = 0; }
    if (nrl_pending) {
        if (b == 13 || b == 10) {
            size_t n;
            text_buf[text_len] = 0;
            n = nrl_text_to_al2(text_buf, nrl_out + 2, sizeof nrl_out - 2);
            if (n > 255) n = 255;
            if (nrl_pending == 1) {
                size_t i;
                /*  &D0 &40 means "say this through the allophone path"; WHICH
                    voice renders allophones is the mode's business, not this
                    function's. In &ED and &EC they are DECtalk's -- that is
                    the whole point of those modes -- so the rules' output has
                    to go the same way allophones written to the port do.
                    It did not: it went straight into sp0256_speak_push(), so
                    |SPO spoke in the SP0256-AL2 voice while the mode said
                    otherwise, in both emulation modes. Mike found it with
                    |SSA1EMU and |SPO,"hello". */
                if (mode_is_allo_emu(mode)) {
                    for (i = 0; i < n; i++) {
                        if (allo_len >= ALLO_MAX) speak_allophones();
                        if (allo_len < ALLO_MAX)
                            allo_buf[allo_len++] =
                                (uint8_t)(nrl_out[2 + i] & 0x3Fu);
                    }
                    speak_allophones();
                } else {
                    for (i = 0; i < n; i++) sp0256_speak_push(nrl_out[2 + i]);
                }
            } else {
                /*  A sync byte, then the count, then the allophones.
                 *
                 *  The sync is what makes this usable without timing. The
                 *  rules run in the main loop, but the Z80's next IN is three
                 *  to six microseconds after its OUT of the carriage return,
                 *  so a caller reading immediately gets a status byte. It
                 *  polls for &AA instead, which no status can be: the SP0256
                 *  modes answer 3F, 7F, BF or FF, the emulation modes those
                 *  or 00, 40, 80. Reads before the reply is ready return the
                 *  status and do not advance anything, so polling costs
                 *  nothing.
                 *
                 *  LambdaSpeak 3 used bit 5 as a ready flag -- WAIT &FBEE,32
                 *  -- which cannot work here, because SP0_FLOAT has bit 5 set
                 *  in every SP0256 status byte.  */
                nrl_out[0] = NRL_SYNC;
                nrl_out[1] = (uint8_t)n;
                dl_src = nrl_out;
                dl_off = 0;
                dl_end = n + 2u;
                dl_gen++;
            }
            text_len    = 0;
            nrl_pending = 0;
            return;
        }
        if (text_len < TEXT_MAX) text_buf[text_len++] = (char)b;
        return;
    }

    if (up_stage) {
        if (up_stage == 1) {
            up_start = b;
            if (up_test == 3) {        /* &F6: the slot, then a fixed 16 KB */
                /*  The 16 KB is still consumed even when the slot is refused,
                    or the protocol would be left half way through an upload
                    with the next command read as image data. */
                rom_refused = !ld_rom_writable(up_start);
                up_off = 0; up_end = ROM_SIZE; up_fill = 0; up_stage = 3;
            } else {
                up_stage = 2;
            }
            return;
        }
        if (up_stage == 2) {
            up_pages = b ? b : 1u;
            up_off   = (uint32_t)up_start * LD_PAGE_BYTES;
            up_end   = up_off + (uint32_t)up_pages * LD_PAGE_BYTES;
            if (up_end > LD_STORE_BYTES) up_end = LD_STORE_BYTES;
            up_fill  = 0;
            if (up_test == 2) {          /* &F7: read back, not write */
                dl_src = ld_store(); dl_off = up_off; dl_end = up_end;
                dl_gen++;
                up_stage = 0;
            } else {
                up_stage = 3;
            }
            return;
        }
        up_buf[up_fill++] = b;
        if (up_fill == LD_PAGE_BYTES) upload_flush();
        if (up_off + up_fill >= up_end) upload_end();
        return;
    }

    if (param_want) {                   /* &DB and &DA collect their bytes */
        param_buf[param_n++] = b;
        if (param_n < param_want) return;
        param_want = 0;
        switch (param_for) {
        case 0xDB: ls4_rtc_set_time(param_buf[0], param_buf[1], param_buf[2]); break;
        /*  &DA takes YEAR, MONTH, DATE, WEEKDAY -- in that order, which is
            the reverse of this function's argument list.

            LambdaSpeak 3's README contradicts itself here: the prose says
            "send the year, month, date, and weekday" and the command table
            two hundred lines later says "Send day, date, month, year". Its
            own RTC.BAS settles it -- `OUT &FBEE,&DA` then y, m, dt, d -- so
            the prose is right and the table is wrong.

            This card had the table's order, so LambdaSpeak 3's own clock
            program, and anything else written for it, would have set the
            date completely wrong. &DB is unaffected: hours, minutes,
            seconds, which is what both documents and the code already
            agree on. */
        case 0xDA: ls4_rtc_set_date(param_buf[3], param_buf[2],
                                    param_buf[1], param_buf[0]);              break;
        case 0xD0:
            /*  A slot is 0-7, so bit 7 of the first byte is free, and that is
                where the flash disc library lives: &D0, &80+sub, n, answered
                as a getter -- sub 0 is how the job is going. See the &D0 case
                below for why not a control byte of its own. */
            if (param_buf[0] & 0x80u)
                getter(param_buf[0] == 0x80u ? ls4_flashdisc_status()
                       : ls4_flashdisc_cmd((uint8_t)(param_buf[0] & 0x7Fu), param_buf[1]));
            else if (param_buf[0] >= LS4_X_SPO)
                extension(param_buf[0], param_buf[1]);
            else
                ld_rom_set_number(param_buf[0], param_buf[1]);
            break;
        }
        return;
    }

    /* Serial mode has a command language of its own, so the whole byte
       stream belongs to it -- including &FF, which introduces a command
       there rather than resetting the card. See ls4_serial_mode.c. */
    if (mode == LS4_MODE_SERIAL) {
        ls4_serialmode_write(b);
        if (ls4_serialmode_left()) { ls4_serial_close(); ls4_proto_reset(); }
        return;
    }

    if (mode == LS4_MODE_DRUM_ARM) {    /* &C0/&C1 likewise: the voice count */
        mode = mode_before_led;
        drum_enter(pending_drum_kind, b ? b : 4u);
        return;
    }

    /* In LambdaDrum mode every byte is a parameter, including 255 -- the
       zero-separator scheme exists precisely so they cannot be mistaken for
       control bytes. LambdaSpeak 3 got this for free by running the mode as a
       blocking sub-loop; here the check has to come first. */
    if (mode == LS4_MODE_LAMBDADRUM && drum_write(b)) return;

    if (b >= 0x80) {
        switch (b) {
        case LS4_CB_RESET:    ls4_proto_reset();
                              ff_fresh = 1; ff_ms = now_ms; return;
        case LS4_CB_SSA1_SP0: speak_buffered(); enter(LS4_MODE_SSA1_SP0); return;
        case LS4_CB_DK_SP0:   speak_buffered(); enter(LS4_MODE_DK_SP0);   return;
        case LS4_CB_SSA1_EMU: speak_buffered(); enter(LS4_MODE_SSA1_EMU); return;
        case LS4_CB_DK_EMU:   speak_buffered(); enter(LS4_MODE_DK_EMU);   return;
        case LS4_CB_AMDRUM:   enter(LS4_MODE_AMDRUM);     return;
        case LS4_CB_DECTALK:  speak_buffered(); enter(LS4_MODE_DECTALK); return;
        case LS4_CB_EPSON:    speak_buffered(); enter(LS4_MODE_EPSON);   return;
        case LS4_CB_FLUSH:    speak_buffered();              return;
        case LS4_CB_STOP:     text_len = 0; allo_len = 0;
                              ls4_speak_stop();              return;
        case LS4_CB_LED:      mode_before_led = mode;
                              mode = LS4_MODE_LED;        return;

        /* Getter delay. Only &E4's 20 ms is representable in a millisecond
           clock; the two fast settings advance once per read instead, which
           from the CPC's side is the same thing. */
        /* The delay itself is meaningless now -- reads advance the sequence
           -- but asking for timed getters still means something: it says
           the caller wants the old five-step protocol. So these are also
           the way back out of handshake mode, and no byte is spent on an
           off switch. */
        case 0xE4: get_delay_ms = 20; handshake = 0; return;
        case 0xE0: case 0xE5: get_delay_ms = 0; handshake = 0; return;

        /* &C7 was LambdaSpeak 3's HAL 9000 quote, which this card does not
           want, so the byte pays for the short getter protocol instead. */
        case LS4_CB_HANDSHAKE: handshake = 1; return;

        /*  LambdaSpeak 3's, given back -- see LS4_CB_EXT in ls4_proto.h.
            Blocking speech halted the Z80 through the card's wait states;
            this card has no such line, so both are accepted and do nothing,
            which is all a program sending them needs. */
        case 0xE8: confirmations = 0; return;
        case 0xE9: confirmations = 1; return;
        case 0xEA: case 0xEB:          return;

        case 0xE7: set_lang = 0; return;      /* English  */
        case 0xE6: set_lang = 1; return;      /* Spanish  */

        /* Getters. &CF's mode byte is LambdaSpeak 1.95's numbering, kept
           because software written for it still asks. */
        case 0xCF: getter((uint8_t)mode);          return;
        case 0xCE: getter(set_volume);             return;
        case 0xCD: getter(set_voice);              return;
        case 0xCC: getter(set_rate_x);             return;
        case 0xCB: getter(set_lang);               return;
        case 0xCA: getter(set_flush_x);            return;
        case 0xC9: getter(LS4_FIRMWARE_VERSION);   return;

        /* Clock. The getters answer through the same 255-sync handshake. */
        /*  &C2: play the card's own synthesised chime, which exercises the
            PCM path with no DECtalk in it and nothing in the sample store.
            LS3.ROM's |PCMTEST sends this byte, and this card had no case for
            it -- so implementing it gives our |PCMTEST something to call and
            stops theirs doing nothing or resetting the card. */
        case 0xC2: ls4_pcm_test(); return;
        case 0xDD: speak_buffered(); say_rtc(ls4_rtc_say_time); return;
        case 0xDC: speak_buffered(); say_rtc(ls4_rtc_say_date); return;
        case 0xD1: speak_buffered(); say_rtc(ls4_rtc_say_temp); return;
        case 0xDB: param_want = 3; param_n = 0; param_for = 0xDB; return;
        case 0xDA: param_want = 4; param_n = 0; param_for = 0xDA; return;
        case 0xD9: case 0xD8: case 0xD7: case 0xD6:
        case 0xD5: case 0xD4: case 0xD3: case 0xD2: {
            if (!get_delay_ms && ls4_bus_fast_getter_taken()) return;
            ls4_time_t t;
            if (!ls4_rtc_get(&t)) { getter(0); return; }
            switch (b) {
            case 0xD9: getter(t.weekday); break;
            case 0xD8: getter(t.date);    break;
            case 0xD7: getter(t.month);   break;
            case 0xD6: getter(t.year);    break;
            case 0xD5: getter(t.sec);     break;
            case 0xD4: getter(t.min);     break;
            case 0xD3: getter(t.hour);    break;
            default:   getter((uint8_t)(t.temp_c < 0 ? 0 : t.temp_c)); break;
            }
            return;
        }

        /* Sample store. &F8 and &F5 erase; a flash erase leaves 0xFF, which
           is what the 25LC1024's chip-erase left too, so a blank store reads
           the same on both. &F5 additionally verifies. */
        case 0xF8: case 0xF5:
            /*  Marked, not done: the erase is 32 sectors and the CPC is
                inside the RSX that asked for it, running from this card's
                ROM. ls4_proto_tick() speaks the verdict once the main loop
                has actually done it -- which is also the first moment the
                answer can be true, since it reads back the flash. */
            ld_store_erase();
            erase_verify = (b == 0xF5);
            say("Erasing the sample store.");
            return;
        case 0xFE: case 0xF9:
            speak_buffered();
            up_stage = 1;
            up_test  = (b == 0xFE);
            return;
        case 0xF7:
            up_stage = 1;
            up_test  = 2;                /* download rather than upload */
            return;

        /* Expansion ROM. &F6 takes a slot then a whole 16 KB image, &D0 a
           slot and the CPC ROM number it should answer to, &C4 one byte to
           turn the emulation on or off. These are the last three control
           bytes LambdaSpeak 3 left unassigned. */
        case 0xF6:
            speak_buffered();
            up_stage = 1;
            up_test  = 3;
            return;
        /*  &D0 also carries the flash disc library (firmware/flashdisc.c), in
            its slot byte's top bit. It had &F2/&F3 for a day, on the strength
            of "absent from LambdaSpeak 3's command set" -- and they are not:
            &F2 is |GETFMODE and |BIGWATCH in TFM's LS3.ROM, &F3 is |XBLKON,
            and docs/ls3-rom-commands.md said so. |GETFMODE sends &F2 and reads
            once, so the program's next two bytes became sub and slot, and a
            PA1-PA5 pause allophone is 0-4: &F2, 4, n erased flash disc n.
            No control byte is free in both sets, so the library went where
            only LambdaSpeak AI's own ROM can reach it. */
        case 0xD0: param_want = 2; param_n = 0; param_for = 0xD0; return;

        /*  LambdaSpeak 3's again since 2026-11-05. &C3 and &C6 were
            PlayCity's switch and status here, and &C5 the bus LEDs -- &C3
            and &C5 took a parameter, so a LambdaSpeak 3 program lost the
            byte after them. All three are behind &D0 now (extension()).
            The echo test and the song are not implemented, only accepted. */
        case 0xC3: say_mode();         return;   /* |SPEAKMODE           */
        case 0xC5: case 0xC6:          return;   /* echo test, "Daisy"   */

        /* Echo-byte mode, from LambdaSpeak FS: every byte from here on goes
           to the LED bar, which in a DIL socket is an eight-bit output port.
           &FF leaves, as it does everywhere else.

           A ROM enable byte used to live here, which was a collision with
           FS. It was redundant anyway -- a slot with no ROM number assigned
           already answers to nothing, so &D0 slot 255 is the off switch. */
        case 0xC4:
            speak_buffered();
            mode = LS4_MODE_ECHO;
            ls4_leds_echo(1);
            return;

        /* Serial, which is also the MP3 player: the Catalex module is a UART
           device, so there is no separate MP3 command group. */
        case LS4_CB_SERIAL:
            speak_buffered();
            mode = LS4_MODE_SERIAL;
            ls4_serialmode_enter();
            return;
        default:
            /* The &8x-&Bx parameter groups: low nibble is the value, 0 is
               the documented default. */
            if ((b & 0xF0u) == LS4_CB_FLUSH_DELAY) { set_flush_x = b & 0x0Fu ? b & 0x0Fu : 10u; return; }
            if ((b & 0xF0u) == LS4_CB_SPEAK_RATE)  { set_rate_x  = b & 0x0Fu ? b & 0x0Fu :  9u; return; }
            if ((b & 0xF0u) == LS4_CB_VOLUME)      { set_volume  = b & 0x0Fu ? b & 0x0Fu : 13u; return; }
            if ((b & 0xF0u) == LS4_CB_VOICE)       { set_voice   = b & 0x0Fu ? b & 0x0Fu :  1u; return; }

            if (b >= LS4_CB_DRUM_LEGACY && b <= LS4_CB_DRUM_LEGACY + 3) {
                speak_buffered();
                drum_enter(DRUM_LEGACY, b - LS4_CB_DRUM_LEGACY + 1u);
            } else if (b == LS4_CB_DRUM_HZ || b == LS4_CB_DRUM_NOTE) {
                /* One more byte gives the voice count, like &F0 and the LEDs. */
                speak_buffered();
                pending_drum_kind = (b == LS4_CB_DRUM_HZ) ? DRUM_HZ : DRUM_NOTE;
                mode_before_led   = mode;
                mode              = LS4_MODE_DRUM_ARM;
            }
            return;                     /* anything else: not implemented */
        }
    }

    /* Content byte. In both SP0 modes that is an allophone; the SP0256 latches
       six bits, so anything above 63 wraps exactly as the real chip does. */
    if (mode == LS4_MODE_SSA1_SP0 || mode == LS4_MODE_DK_SP0) {
        sp0256_speak_push(b & 0x3F);
        return;
    }

    /* Same six-bit allophone stream, but held for DECtalk. The buffer is
       flushed when it fills, when &DE arrives, or when the tick decides the
       CPC has stopped writing. */
    if (mode_is_allo_emu(mode)) {
        allo_dirty = 1;          /* the tick stamps it; this layer has no clock */
        /* It has arrived; allo_buf can answer for it from here on. The SP0
           modes clear this in sp0256_speak_push() for the same reason. */
        sp0256_ald_pending = 0u;
        allo_buf[allo_len++] = (uint8_t)(b & 0x3F);
        if (allo_len == ALLO_MAX) speak_allophones();
        return;
    }

    if (mode == LS4_MODE_DECTALK || mode == LS4_MODE_EPSON) {
        if (b == 13 || b == 10) { speak_buffered(); return; }
        if (text_len < TEXT_MAX) text_buf[text_len++] = (char)b;
        return;
    }
}

/*  The six bits a real LambdaSpeak never drives.

    LambdaSpeak 3's CPLD assigns only bits 7 and 6 of the status register:

        always @(posedge oSPEECH_READ_SPO_SSA1)
           //spo_status_ssa1[5:0] <= 'bzzzzzz ;
                spo_status_ssa1[7] <= i_SPO256_SBY ;
                spo_status_ssa1[6] <= i_SPO256__LRQ ;

    and then drives the whole register onto ioCPC_DATA. Bits 5..0 are
    therefore never driven at all: they float on the CPC's data bus, where
    they read as ones.

    This firmware returned them as zeros, so an idle SSA-1 read 0x80 here
    where real hardware reads 0xBF. Amstrad's own SSA-1 demo disk answered
    "SSA1 not operational" and Roland in Space stayed silent, while the
    DK'tronics ROM -- which evidently looks only at its own bit -- worked
    perfectly. Found by reading the CPLD rather than by guessing at the
    bits, after swapping them turned out to change nothing.  */
#define SP0_FLOAT 0x3Fu

/*  Status byte, read back from &FBEE.

    The bit positions come from LambdaSpeak 3's CPLD, where the SSA-1 reports
    SBY in bit 7 and /LRQ in bit 6, and the DK'tronics reports them the other
    way round. Note /LRQ is active low on a real SP0256: it goes LOW when the
    chip can accept another allophone.

    That reproduces the documented SSA-1 values exactly:
        idle, nothing to do   SBY=1, /LRQ=0  -> 0x80 = 128 = READY
        speaking, can accept  SBY=0, /LRQ=0  -> 0x00 =   0 = BUSY

    The DK'tronics READY value documented for LambdaSpeak 3 is 255, which this
    mapping does not produce, and the LambdaSpeak 3 notes say the difference
    between DK EMU and DK SP0 is one "the existing software does not care"
    about, since only BUSY matters there. Left as the straight bit swap until
    Roland in Space and Jump Jet say otherwise on real hardware. */
/* The CPC has completed a read of one of our ports. This is the whole point
   of the read-triggered handshake: the bus cycle itself advances whatever
   sequence is in flight, so neither side has to count time. On LambdaSpeak 3
   the CPLD held a byte and the ATmega could not learn in time that it had
   been taken; here the PIO state machine *is* the read and says so. */
void ls4_proto_read_event(void) { ls4_proto_read_event_at(LS4_ADDR_SSA1); }

void ls4_proto_read_event_at(uint16_t addr)
{
    if (dl_off < dl_end) { dl_off++; return; }

    /*  MIDI IN is consumed by a read of the data port and only of the data
        port: &FBFE is a flag that may be polled as hard as the caller likes
        without a byte going missing. This is why the event carries the
        address -- a download streams through one port, but MIDI uses both,
        for different things. */
    if (mode == LS4_MODE_MIDI) {
        if (addr != LS4_ADDR_DK) midi_in_advance();
        return;
    }

    /* Serial mode runs its own reply sequence -- value, 0, READY -- and it
       is advanced here for the same reason the getters are. */
    if (mode == LS4_MODE_SERIAL) { ls4_serialmode_read_event(); return; }

    if (get_state == GET_IDLE) return;

    /* In handshake mode a getter is one command, one read, one value --
       no busy byte, no 255 sentinel, no previous-value bookkeeping. */
    if (handshake) { get_state = GET_IDLE; return; }

    get_state = get_state == GET_BUSY  ? GET_VALUE
              : get_state == GET_VALUE ? GET_SYNC
              : get_state == GET_SYNC  ? GET_ZERO : GET_IDLE;
}

/* True while a read-advanced sequence is in flight, so the bus layer knows
   to queue one byte at a time instead of filling the FIFO. */
/*  A download's byte `ahead` places past the one the CPC will read next,
    or 0 if the stream does not reach that far.

    This exists so the bus layer can keep the read FIFO *full* of a stream
    instead of holding one byte at a time. A stream's bytes are known in
    advance, which is what makes it safe: the FIFO's own level says how many
    have been handed over but not yet taken, so `dl_off + level` is exactly
    the next byte to load, and the invariant survives every read. One byte at
    a time was a race the CPC lost whenever it read faster than the main loop
    refills -- which a ROM reading an &E9 reply in tight machine code does
    easily, and that is why the vector head stalled mid-word. */
int ls4_proto_dl_peek(uint32_t ahead, uint8_t *out)
{
    const uint32_t at = dl_off + ahead;
    if (at >= dl_end) return 0;
    *out = dl_src[at];
    return 1;
}

/*  Where a download has got to, and how much of it is left, so the bus
    layer can hand the rest to a DMA channel instead of feeding it by hand.

    A stream is the one thing on this card that a DMA can serve better than
    the main loop can: the bytes are contiguous and already known, and the
    PIO state machine raises a DREQ every time its TX FIFO has room. The main
    loop cannot win that race -- the FIFO is four deep, it refills once every
    nine microseconds or so, and a ROM reading in tight machine code empties
    it in twelve. Measured on the vector head's &E9 reply: 13 of 42 reads
    starved even with the FIFO kept full in software. */
const uint8_t *ls4_proto_dl_ptr(void)
{
    return (dl_off < dl_end) ? &dl_src[dl_off] : NULL;
}

uint32_t ls4_proto_dl_left(void)
{
    return (dl_off < dl_end) ? (dl_end - dl_off) : 0u;
}

uint32_t ls4_proto_dl_gen(void) { return dl_gen; }

void ls4_proto_dl_finish(void) { dl_off = dl_end; }

/*  True while &C7 handshake mode is on: one command, one read, one value.
    The bus layer needs to know because a handshake value is *static* until
    the CPC reads it, which makes it safe to replicate across the whole read
    FIFO -- and that is what makes a getter immune to a starved read. */
int ls4_proto_handshake(void) { return handshake; }

int ls4_proto_read_pending(void)
{
    if (mode == LS4_MODE_SERIAL && ls4_serialmode_read_pending()) return 1;
    return dl_off < dl_end || get_state != GET_IDLE;
}

/*  The status byte to show the instant an allophone is written, before the
    main loop has run at all.

    The CPC can read 4 us after its OUT -- far inside one pass of the main
    loop -- so the write ISR has to prime the read FIFOs itself. It needs the
    byte without computing anything that touches the speech core, and the
    answer is fixed: SBY low because an allophone was just handed over, and
    /LRQ high because the latch now holds it.

    Returns 0 when there is no such byte, which means the caller must leave
    the FIFOs alone: a download or a getter is streaming through the same
    port and its sequence must not be disturbed, and the LS4 native modes do
    not report SP0256 bits at all.  */
int ls4_proto_status_ald(uint8_t *busy, uint8_t *taken)
{
    if (dl_off < dl_end || get_state != GET_IDLE) return 0;

    /*  Both bytes are fixed, which is what lets an interrupt serve them
        without computing anything.

        busy  -- the latch has just been written: SBY low because an allophone
                 was handed over, /LRQ high because the latch holds it.
        taken -- the sequencer has taken the latch, microseconds later: SBY
                 still low, /LRQ low again. SBY and /LRQ are both 0, so this
                 is SP0_FLOAT in either mode, which is the 3f that Roland in
                 Space wants from its third read.  */
    switch (mode) {
    case LS4_MODE_SSA1_SP0:
        *busy = (uint8_t)(SP0_FLOAT | 0x40u); *taken = SP0_FLOAT; return 1;
    case LS4_MODE_DK_SP0:
        *busy = (uint8_t)(SP0_FLOAT | 0x80u); *taken = SP0_FLOAT; return 1;
    /* The emulation modes answer the same handshake, with no floating bits:
       LambdaSpeak 3 drove these from a port it held at zero. */
    /*  These carry SP0_FLOAT for the same reason the two above do, and
     *  they must: this function is what the *write ISR* puts into the read
     *  FIFOs at the 4 us mark, while ls4_proto_status_at() is what the main
     *  loop serves the rest of the time. If the two disagree about the low
     *  bits, a game sees the byte change shape under it mid-handshake.
     *
     *  They did disagree, for an hour on 2026-10-21: the float bits were
     *  added to status_at() and not here, so &ED served &BF idle and then
     *  &40 busy. `h` did not catch it, because `h` walks the main-loop
     *  status and not the ISR priming -- the same gap that once had a trace
     *  agreeing with the firmware while the CPC got something else. */
    case LS4_MODE_SSA1_EMU:
        *busy = (uint8_t)(SP0_FLOAT | 0x40u); *taken = SP0_FLOAT; return 1;
    case LS4_MODE_DK_EMU:
        *busy = (uint8_t)(SP0_FLOAT | 0x80u); *taken = SP0_FLOAT; return 1;
    default:
        return 0;
    }
}

uint8_t ls4_proto_status(void) { return ls4_proto_status_at(LS4_ADDR_SSA1); }

uint8_t ls4_proto_status_at(uint16_t addr)
{
    /* A download streams a byte per read, until the requested pages run out. */
    if (dl_off < dl_end) return dl_src[dl_off];

    /* A getter in progress owns the bus until its sequence has played out. */
    if (get_state != GET_IDLE) {
        if (handshake) return get_value;     /* &C7: the value, and that is all */
        return get_state == GET_VALUE ? get_value
             : get_state == GET_SYNC  ? 255u : 0u;
    }

    int sby     = sp0256_speak_sby();        /* 1 = idle                     */
    int lrq_low = sp0256_speak_lrq();        /* 1 = can accept -> /LRQ low   */

    switch (mode) {
    case LS4_MODE_SSA1_SP0:
        return (uint8_t)(SP0_FLOAT | (sby ? 0x80 : 0) | (lrq_low ? 0 : 0x40));
    case LS4_MODE_DK_SP0:
        return (uint8_t)(SP0_FLOAT | (sby ? 0x40 : 0) | (lrq_low ? 0 : 0x80));
    /*  The emulation modes are polled through the same port by the same
        software, so they report the same three states -- and they have to,
        because Roland in Space's detection is three reads inside 25 us
        whichever synthesiser is behind the port:

            idle                 &80   nothing written, nothing speaking
            just written         &40   the latch holds an allophone
            latch taken          &00   speaking, and able to take another

        LambdaSpeak 3 used exactly these values here too; see
        ls199hardware.h's speech_idle_loadme / speech_busy /
        speech_speaking_loadme, which set no low bits at all -- unlike the SP0
        modes above, where the unused bits float high on the real part.

        The latch state cannot come from DECtalk or from allo_buf, because the
        write reaches neither until the main loop has run. It comes from the
        interrupt that saw the write, the same source the SP0 modes use. */
    /*  The float bits belong here too, added 2026-10-21.
     *
     *  LambdaSpeak 3 set no low bits at all in these modes, and this card
     *  copied it. But the point of an emulation mode is to be
     *  indistinguishable from the part at the port, and on a real SP0256 the
     *  unused data lines float high -- which is why the SP0 modes above
     *  carry SP0_FLOAT and read &BF/&7F/&3F where these read &80/&40/&00.
     *
     *  Masked with &C0 the two are identical, so anything that masks cannot
     *  tell them apart; anything that looks at the whole byte can. Roland in
     *  Space passed detection in &E2 and failed it in &ED with every other
     *  explanation eliminated -- the ports now decode correctly, the write
     *  queue no longer drops anything, and the card was answering &80 with
     *  `AND C0 = 80` throughout while the game wrote three bytes and gave up.
     *  The low bits are what was left.
     *
     *  LS3 never exercised this: it has a real SP0256 on board, so Roland
     *  there ran on the chip, not through the emulation. */
    case LS4_MODE_SSA1_EMU: {
        const int latch = sp0256_ald_latch_active();
        const int idle  = !latch && !sp0256_ald_outstanding()
                          && ls4_speak_idle() && !allo_len;
        return (uint8_t)(SP0_FLOAT | (idle ? 0x80 : 0) |
                         ((latch || allo_len >= ALLO_MAX) ? 0x40 : 0));
    }
    case LS4_MODE_DK_EMU: {
        const int latch = sp0256_ald_latch_active();
        const int idle  = !latch && !sp0256_ald_outstanding()
                          && ls4_speak_idle() && !allo_len;
        return (uint8_t)(SP0_FLOAT | (idle ? 0x40 : 0) |
                         ((latch || allo_len >= ALLO_MAX) ? 0x80 : 0));
    }
    case LS4_MODE_DECTALK:
    case LS4_MODE_EPSON:
        /* LambdaSpeak 3's native modes use 32 for READY, 0 for BUSY. */
        return ls4_speak_idle() ? 32 : 0;
    case LS4_MODE_SERIAL:
        return ls4_serialmode_status();
    /*  The Ultimate MIDI Card answers &FBFE with "is an incoming byte
        waiting" and &FBEE with the byte itself, and so does this. The two
        ports give different answers at the same instant, which is the only
        place in the protocol where that happens and the reason this function
        takes an address at all.

        A read of &FBEE drops the byte -- see ls4_proto_read_event_at() --
        so this one must not. It peeks. */
    case LS4_MODE_MIDI:
        return addr == LS4_ADDR_DK ? (uint8_t)(midi_in_avail() ? 1u : 0u)
                                   : midi_in_peek();
    case LS4_MODE_LAMBDADRUM:
        /* The parser always has room for the next byte, so this is only ever
           a "still playing" indication for software that wants one. */
        return ld_active_voices() ? 0 : 32;
    default:
        return 0;                            /* BUSY */
    }
}

void ls4_proto_amdrum(uint8_t sample)
{
    if (mode == LS4_MODE_AMDRUM) ls4_audio_sample(sample);
}

int ls4_proto_wants_direct_audio(void)
{
    return mode == LS4_MODE_AMDRUM;
}

ls4_mode_t ls4_proto_mode(void) { return mode; }
uint8_t    ls4_proto_led(void)  { return led_byte; }
