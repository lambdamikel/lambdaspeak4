/* LambdaSpeak 4, GPL-3. */
#include "ls4_proto.h"
#include "sp0256_speak.h"

/* Weak so the host harness can capture samples instead of driving hardware. */
__attribute__((weak)) void ls4_audio_sample(uint8_t level) { (void)level; }
__attribute__((weak)) int  ls4_speak_line(const char *t) { (void)t; return 1; }
__attribute__((weak)) void ls4_speak_stop(void) { }
__attribute__((weak)) int  ls4_speak_idle(void) { return 1; }

/* Text arriving a byte at a time from the CPC, spoken on CR or on &DE. */
#define TEXT_MAX 200
static char text_buf[TEXT_MAX + 1];
static int  text_len;

static void speak_buffered(void)
{
    if (!text_len) return;
    text_buf[text_len] = 0;
    ls4_speak_line(text_buf);
    text_len = 0;
}

static ls4_mode_t mode;
static ls4_mode_t mode_before_led;
static uint8_t    led_byte;

void ls4_proto_reset(void)
{
    /* LambdaSpeak 3 comes up in SSA-1 emulation, which is its DECtalk-backed
       mode. Until DECtalk lands in stage 4 the nearest honest equivalent is
       the SP0256-backed SSA-1 mode, which is also the more authentic one. */
    mode = LS4_MODE_SSA1_SP0;
    text_len = 0;
    sp0256_speak_init();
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

    if (b >= 0x80) {
        switch (b) {
        case LS4_CB_RESET:    ls4_proto_reset();          return;
        case LS4_CB_SSA1_SP0: enter(LS4_MODE_SSA1_SP0);   return;
        case LS4_CB_DK_SP0:   enter(LS4_MODE_DK_SP0);     return;
        case LS4_CB_AMDRUM:   enter(LS4_MODE_AMDRUM);     return;
        case LS4_CB_DECTALK:  speak_buffered(); enter(LS4_MODE_DECTALK); return;
        case LS4_CB_EPSON:    speak_buffered(); enter(LS4_MODE_EPSON);   return;
        case LS4_CB_FLUSH:    speak_buffered();              return;
        case LS4_CB_STOP:     text_len = 0; ls4_speak_stop(); return;
        case LS4_CB_LED:      mode_before_led = mode;
                              mode = LS4_MODE_LED;        return;
        default:              return;   /* not implemented yet: ignore */
        }
    }

    /* Content byte. In both SP0 modes that is an allophone; the SP0256 latches
       six bits, so anything above 63 wraps exactly as the real chip does. */
    if (mode == LS4_MODE_SSA1_SP0 || mode == LS4_MODE_DK_SP0) {
        sp0256_speak_push(b & 0x3F);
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
    case LS4_MODE_DECTALK:
    case LS4_MODE_EPSON:
        /* LambdaSpeak 3's native modes use 32 for READY, 0 for BUSY. */
        return ls4_speak_idle() ? 32 : 0;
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
