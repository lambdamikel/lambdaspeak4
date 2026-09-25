/* LambdaSpeak 4, GPL-3. */
#include "ls4_proto.h"
#include "sp0256_speak.h"
#include "allophone_map.h"
#include "lambdadrum.h"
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
#define FLUSH_DELAY_MS 120
static uint32_t last_write_ms;
static int      allo_dirty;      /* a write happened since the last tick */

static ls4_allo_timing_t allo_timing = LS4_ALLO_TIMING_PAUSES;

static ls4_mode_t mode;
static ls4_mode_t mode_before_led;
static uint8_t    led_byte;

/* LambdaDrum's parameter parser. Every parameter byte is preceded by a 0,
   which is what lets a parameter take any value 0-255 without colliding with
   the control-byte space -- 255 is a legal channel number, meaning "leave the
   mode". The cost is that no parameter can itself be 0, which is why page 0
   cannot hold samples. Reproduced from LambdaSpeak 3 exactly. */
typedef enum { DRUM_LEGACY, DRUM_HZ, DRUM_NOTE } drum_kind_t;
static drum_kind_t drum_kind;
static unsigned    drum_channels;
static int         drum_last_was_zero;
static uint8_t     drum_p[4];      /* channel, startPage, nPages, speed  */
static int         drum_n;         /* how many of those are filled       */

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
    if (!drum_last_was_zero) return 1;            /* stray byte, as LS3 does */

    if (drum_n == 0) {
        /* Only a real channel, the SP0256 escape or the exit code is taken;
           anything else leaves the parser waiting, exactly as LS3 does. */
        int escape = (drum_kind != DRUM_NOTE) && (b == 8);
        if (!((b >= 1 && b <= drum_channels) || escape || b == 255)) return 1;
        if (b == 255) { ld_stop_all(); ls4_proto_reset(); return 1; }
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
    char line[32 + ALLO_MAX * 8];
    int  n;

    if (!allo_len) return;
    n = snprintf(line, sizeof line, "[:phone arpa speak on][");
    if (ls4_allo_to_dectalk(allo_buf, (size_t)allo_len,
                            line + n, sizeof line - (size_t)n - 2,
                            allo_timing) < sizeof line - (size_t)n - 2) {
        strcat(line, "]");
        ls4_speak_line(line);
    }
    allo_len = 0;
}

static void speak_buffered(void)
{
    if (mode_is_allo_emu(mode)) { speak_allophones(); return; }
    if (!text_len) return;
    text_buf[text_len] = 0;
    ls4_speak_line(text_buf);
    text_len = 0;
}

void ls4_proto_reset(void)
{
    /* LambdaSpeak 3 comes up in &ED, the DECtalk-backed SSA-1 emulation, so
       that SSA-1 software such as Roland in Space speaks without being
       configured first. Now that DECtalk is here, so does this. */
    mode = LS4_MODE_SSA1_EMU;
    text_len = 0;
    allo_len = 0;
    allo_dirty = 0;
    drum_n = 0;
    drum_last_was_zero = 0;
    ld_stop_all();
    sp0256_speak_init();
}

void ls4_proto_set_allo_timing(ls4_allo_timing_t t) { allo_timing = t; }

/* The flush timer for &ED / &EC. This layer has no clock of its own, so the
   caller supplies one: a write only marks the buffer dirty, and the next
   tick stamps it with the current time. */
void ls4_proto_tick(uint32_t now_ms)
{
    if (allo_dirty) { last_write_ms = now_ms; allo_dirty = 0; return; }
    if (!mode_is_allo_emu(mode) || !allo_len) return;
    if ((uint32_t)(now_ms - last_write_ms) >= FLUSH_DELAY_MS) speak_allophones();
}

static void enter(ls4_mode_t m)
{
    mode = m;
}

void ls4_proto_write(uint8_t b)
{
    if (mode == LS4_MODE_LED) {         /* &F0 consumes exactly one byte */
        led_byte = b;
        mode = mode_before_led;
        return;
    }

    /* In LambdaDrum mode every byte is a parameter, including 255 -- the
       zero-separator scheme exists precisely so they cannot be mistaken for
       control bytes. LambdaSpeak 3 got this for free by running the mode as a
       blocking sub-loop; here the check has to come first. */
    if (mode == LS4_MODE_LAMBDADRUM && drum_write(b)) return;

    if (b >= 0x80) {
        switch (b) {
        case LS4_CB_RESET:    ls4_proto_reset();          return;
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
        default:
            if (b >= LS4_CB_DRUM_LEGACY && b <= LS4_CB_DRUM_LEGACY + 3) {
                speak_buffered();
                drum_enter(DRUM_LEGACY, b - LS4_CB_DRUM_LEGACY + 1u);
            } else if (b >= LS4_CB_DRUM_HZ && b <= LS4_CB_DRUM_HZ + 3) {
                speak_buffered();
                drum_enter(DRUM_HZ, b - LS4_CB_DRUM_HZ + 1u);
            } else if (b == LS4_CB_DRUM_NOTE) {
                speak_buffered();
                drum_enter(DRUM_NOTE, LD_MAX_VOICES);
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
uint8_t ls4_proto_status(void)
{
    int sby     = sp0256_speak_sby();        /* 1 = idle                     */
    int lrq_low = sp0256_speak_lrq();        /* 1 = can accept -> /LRQ low   */

    switch (mode) {
    case LS4_MODE_SSA1_SP0:
        return (uint8_t)((sby ? 0x80 : 0) | (lrq_low ? 0 : 0x40));
    case LS4_MODE_DK_SP0:
        return (uint8_t)((sby ? 0x40 : 0) | (lrq_low ? 0 : 0x80));
    /* The emulation modes are polled through the same port by the same
       software, so they report the same bits -- driven by DECtalk, and by a
       buffer that can always take another allophone until it is full. */
    case LS4_MODE_SSA1_EMU:
        return (uint8_t)((ls4_speak_idle() && !allo_len ? 0x80 : 0) |
                         (allo_len < ALLO_MAX ? 0 : 0x40));
    case LS4_MODE_DK_EMU:
        return (uint8_t)((ls4_speak_idle() && !allo_len ? 0x40 : 0) |
                         (allo_len < ALLO_MAX ? 0 : 0x80));
    case LS4_MODE_DECTALK:
    case LS4_MODE_EPSON:
        /* LambdaSpeak 3's native modes use 32 for READY, 0 for BUSY. */
        return ls4_speak_idle() ? 32 : 0;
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
