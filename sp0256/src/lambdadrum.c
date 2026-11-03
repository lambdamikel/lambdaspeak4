/* LambdaDrum: polyphonic PCM sample playback. LambdaSpeak 4, GPL-3. */
#include "lambdadrum.h"
#include "psg.h"            /* LS4_HOT: the mixer path lives in SRAM */
#include <string.h>

/* LambdaSpeak 3's Timer 2 ran at F_CPU/8 = 20 MHz/8, and `speed` was the
   number of those ticks between samples. */
#define LD_LEGACY_TIMER_HZ 2500000u
/* What the 25LC1024 could actually sustain, one SPI transaction a byte:
   the rate LambdaSpeak 3 reached whenever `speed` asked for more. */
#define LD_LEGACY_MAX_HZ   (LD_LEGACY_TIMER_HZ / 156u)

/* The calibrated mode's byte is Hz/125: one byte covers 125 Hz to 31875 Hz
   in steps small enough to be inaudible at the rates samples actually use. */
#define LD_HZ_STEP 125u

/* 2^(n/12) in 16.16, so note mode needs no floating point. */
static const uint32_t ld_semitone_q16[12] = {
     65536,  69433,  73562,  77936,  82570,  87480,
     92682,  98193, 104032, 110218, 116772, 123715
};

typedef struct {
    uint32_t phase;     /* 16.16 offset into the region                  */
    uint32_t inc;       /* 16.16 step per output sample                  */
    uint32_t start;     /* byte offset into the store                    */
    uint32_t len;       /* region length in bytes                        */
    uint32_t rate;      /* Hz, kept for diagnostics                      */
    uint8_t  vel;       /* 0..255, 255 is unity                          */
    uint8_t  active;
} ld_voice_t;

static ld_voice_t  voices[LD_MAX_VOICES];
static ld_sample_t samples[LD_MAX_SAMPLES];
static unsigned    n_voices = 4;
static uint32_t    out_rate = 11025;

/* Default store: real, so the host harness and the tests have somewhere to
   put samples without the firmware being present. The firmware overrides
   ld_store() to point into flash instead. */
static uint8_t ld_default_store[LD_STORE_BYTES];

__attribute__((weak)) const uint8_t *ld_store(void) { return ld_default_store; }

__attribute__((weak)) int  ld_store_commit_pending(void) { return 0; }
__attribute__((weak)) void ld_store_erase(void)
{
    memset(ld_default_store, 0xFF, sizeof ld_default_store);
}
__attribute__((weak)) void ld_store_commit(void) { }

__attribute__((weak)) void ld_store_write(uint32_t off, const uint8_t *data, uint32_t n)
{
    if (off >= LD_STORE_BYTES) return;
    if (off + n > LD_STORE_BYTES) n = LD_STORE_BYTES - off;
    memcpy(ld_default_store + off, data, n);
}

void ld_init(uint32_t output_rate)
{
    out_rate = output_rate ? output_rate : 11025;
    memset(voices, 0, sizeof voices);
    memset(samples, 0, sizeof samples);
    memset(ld_default_store, 127, sizeof ld_default_store);  /* 127 is silence */
}

void ld_set_voices(unsigned n)
{
    if (n < 1) n = 1;
    if (n > LD_MAX_VOICES) n = LD_MAX_VOICES;
    n_voices = n;
}

/*  The persisted sample table. The firmware's store (firmware/drum_store.c)
    overrides all of these and keeps them in their own flash sector; these
    weak ones keep the entries in the engine's array and have nothing to save
    them to, which is what the host harness needs to exercise note mode. */
__attribute__((weak)) void ld_table_set(unsigned i, const ld_sample_t *s,
                                        const char *name)
{
    (void)name;
    ld_set_sample(i, s);
}

__attribute__((weak)) int ld_table_get(unsigned i, ld_sample_t *out)
{
    if (i >= LD_MAX_SAMPLES || !out) return 0;
    *out = samples[i];
    return samples[i].n_pages != 0;
}

__attribute__((weak)) const char *ld_table_name(unsigned i) { (void)i; return ""; }
__attribute__((weak)) int         ld_table_count(void) { return (int)LD_MAX_SAMPLES; }
__attribute__((weak)) void        ld_table_save(void) { }
__attribute__((weak)) int         ld_table_load(void) { return 0; }

void ld_set_sample(unsigned i, const ld_sample_t *s)
{
    if (i < LD_MAX_SAMPLES && s) samples[i] = *s;
}

void ld_stop_all(void)
{
    unsigned i;
    for (i = 0; i < LD_MAX_VOICES; i++) voices[i].active = 0;
}

/* The 16.16 accumulator that replaces the AVR's tick counter. Any rate is
   reachable and the pitch resolution is about a thousandth of a cent, where
   `speed` could only land on 2500000/n. */
static void trigger(unsigned v, uint8_t start_page, uint8_t n_pages,
                    uint32_t rate, uint8_t vel)
{
    if (v >= n_voices || !n_pages || !rate) return;

    voices[v].start  = (uint32_t)start_page * LD_PAGE_BYTES;
    voices[v].len    = (uint32_t)n_pages    * LD_PAGE_BYTES;
    if (voices[v].start >= LD_STORE_BYTES) { voices[v].active = 0; return; }
    if (voices[v].start + voices[v].len > LD_STORE_BYTES)
        voices[v].len = LD_STORE_BYTES - voices[v].start;

    voices[v].rate   = rate;
    voices[v].inc    = (uint32_t)(((uint64_t)rate << 16) / out_rate);
    voices[v].phase  = 0;
    voices[v].vel    = vel ? vel : 255;
    /* LambdaSpeak 3 set the voice to 127 here, which put a full-scale step
       into the mix until the first sample loaded -- an audible tick on every
       trigger. Starting at the sample itself removes it. */
    voices[v].active = 1;
}

void ld_trigger_legacy(unsigned voice, uint8_t start_page, uint8_t n_pages,
                       uint8_t speed)
{
    uint32_t hz;

    if (!speed) return;                    /* the 0 separator forbids it anyway */

    /*  LambdaSpeak 3's own ceiling, reproduced.
     *
     *  `speed` is a delay in Timer 2 ticks and Timer 2 ran at F_CPU/8 = 2.5 MHz
     *  (lambdaspeak.c: TCCR2B = 1 << CS21), so the arithmetic below is right.
     *  But the rate it asks for was often one the hardware could not reach:
     *  the sample byte came out of a 25LC1024 over SPI, one transaction per
     *  byte, inside a polled loop. Below about speed 156 the delay stopped
     *  mattering and the loop simply ran flat out, at around 16 kHz -- which
     *  is why the DR-660 kit is recorded at 16 kHz and why LambdaMikel's own
     *  1999-era drum demo calls itself "An 8 Bit 16 kHz PCM Drum Computer".
     *
     *  That demo sends speed 5. Taken literally that is 500 kHz, and this
     *  store is memory-mapped flash with no SPI transaction to slow it down,
     *  so every sample would be played 32 times too fast -- a click instead of
     *  a drum. The formula was faithfully reimplemented and the limit that
     *  made it usable was not.
     *
     *  So the rate saturates where LambdaSpeak 3's did. The two meet at speed
     *  156, 16026 Hz, which is presumably how the kit's rate was chosen in the
     *  first place. Above that the delay dominates and the arithmetic stands;
     *  below it, this is what the EEPROM could actually do.
     *
     *  The pitch-error table in docs/stage5-lambdadrum.md therefore describes
     *  speeds of 156 and up. Below that, real hardware gave one rate.  */
    hz = LD_LEGACY_TIMER_HZ / speed;
    if (hz > LD_LEGACY_MAX_HZ) hz = LD_LEGACY_MAX_HZ;

    trigger(voice, start_page, n_pages, hz, 255);
}

void ld_trigger_hz(unsigned voice, uint8_t start_page, uint8_t n_pages,
                   uint8_t rate_div125)
{
    trigger(voice, start_page, n_pages, (uint32_t)rate_div125 * LD_HZ_STEP, 255);
}

unsigned ld_voices(void) { return n_voices; }

void ld_trigger_note(unsigned voice, uint8_t sample, uint8_t note,
                     uint8_t velocity)
{
    const ld_sample_t *s;
    int      delta, octave, semi;
    uint64_t rate;

    if (sample >= LD_MAX_SAMPLES) return;
    s = &samples[sample];
    if (!s->n_pages || !s->native_rate) return;

    /* Split the interval into octaves and semitones so the table stays at
       twelve entries and the shift stays exact. */
    delta  = (int)note - (int)s->root_note;
    octave = delta / 12;
    semi   = delta - octave * 12;
    if (semi < 0) { semi += 12; octave--; }

    rate = ((uint64_t)s->native_rate * ld_semitone_q16[semi]) >> 16;
    if (octave > 0) rate <<= octave;
    else if (octave < 0) rate >>= -octave;
    if (rate == 0 || rate > 4000000u) return;

    trigger(voice, s->start_page, s->n_pages, (uint32_t)rate, velocity);
}

int16_t LS4_HOT(ld_next_sample)(void)
{
    const uint8_t *store = ld_store();
    int32_t  sum = 0;
    unsigned v;

    for (v = 0; v < n_voices; v++) {
        uint32_t idx;
        int32_t  s;

        if (!voices[v].active) continue;

        idx = voices[v].phase >> 16;
        if (idx >= voices[v].len) { voices[v].active = 0; continue; }

        /* Unsigned 8-bit with 127 as silence, as it sat in the EEPROM.

           Interpolated between neighbours rather than taken nearest: a kit
           recorded at 16 kHz and played through a 22050 Hz mixer is being
           resampled, and picking the nearest sample folds everything above
           the output Nyquist back down as a rattle instead of letting it
           roll off. Two loads and a multiply. */
        {
            uint32_t frac = voices[v].phase & 0xFFFFu;
            int32_t  a = (int32_t)store[voices[v].start + idx] - 127;
            int32_t  b = (idx + 1u < voices[v].len)
                       ? (int32_t)store[voices[v].start + idx + 1u] - 127 : 0;
            s = a + (((b - a) * (int32_t)frac) >> 16);
        }
        if (voices[v].vel != 255) s = (s * (int32_t)voices[v].vel) >> 8;
        sum += s;

        voices[v].phase += voices[v].inc;
    }

    /* LambdaSpeak 3 summed into an 8-bit PWM register and clipped at 0 and
       254, so the mix saturates at +/-127 around silence. Kept, because four
       loud voices clipping is part of how the original sounds; with more
       voices than that, velocity is how you stay under it. */
    if (sum >  127) sum =  127;
    if (sum < -127) sum = -127;

    return (int16_t)(sum * 256);
}

int ld_active_voices(void)
{
    unsigned v; int n = 0;
    for (v = 0; v < n_voices; v++) if (voices[v].active) n++;
    return n;
}

uint32_t ld_voice_rate(unsigned voice)
{
    return voice < LD_MAX_VOICES ? voices[voice].rate : 0;
}
