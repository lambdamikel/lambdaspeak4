/* The boot announcement for LambdaSpeak AI.  GPL-3.
 *
 * Three engines in turn, because the point is to show what the card is:
 * DECtalk speaks, then the SP0256-AL2 emulation says the same thing in its
 * own 1985 voice, then a synthesised gong goes through the PCM path. The
 * clock joins in too, so a cold start reads out the time -- the time only.
 * It used to say the date and the temperature as well, which was three
 * sentences of clock on a boot nobody is waiting to hear the weather from.
 *
 * It is a state machine driven from the main loop rather than a blocking
 * sequence, because it lasts the better part of ten seconds and the CPC bus
 * has to keep being serviced the whole time. Nothing here waits.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "greet.h"
#include "playcity.h"
#include "audio_mix.h"
#include "sp0256_speak.h"
#include "ls4_rtc.h"
#include "dectalk_speak.h"

#define RATE 22050

/* The ring is 2048 samples; "nearly empty" rather than exactly empty
 * because the consumer is pulling from it the whole time and an exact
 * comparison would be a race of its own. */
#define DECTALK_RING_NEARLY_EMPTY 2040

/* "LAMBDUH SPEEK AY IGH REDDY" put through the NRL rules.
 *
 * The spelling is deliberate and the obvious one does not work: LAMBDA ends
 * in AE, the vowel in "cat", rather than a schwa, and EYE comes out as
 * IY IH instead of the diphthong -- so the letters A and I need AY and IGH.
 * Produced with sp0256/host/say_rules and pasted here rather than linking
 * the whole NRL rule table into the firmware for one fixed phrase. */
static const uint8_t greeting[] = {
    45, 26, 16,  0, 63,  0, 21, 15,  2, 55,
     0,  9, 19,  0, 41,  2, 20,  2,  6,  2,
    14,  7,  0, 21, 19,  4,
};

/* A chime, not a gong -- and the difference is entirely in the ratios.
 *
 * The first version used a real gong's partials (1.52, 2.76, 3.76 ...),
 * which are deliberately not whole multiples of anything. That is what
 * makes struck metal sound like struck metal, and it is also what makes it
 * sound ominous: none of those intervals belong to a chord.
 *
 * These are a major triad across two octaves instead -- root, major third,
 * fifth, octave, and so on -- so every partial consonates with every other.
 * Same synthesis, entirely different mood. The pitch went up three and a
 * half times as well, from 146.8 Hz to C5. */
#define GONG_F0      261.63f
#define GONG_SAMPLES (RATE * 11 / 10)
#define GONG_FADE    (RATE * 18 / 100)   /* raised-cosine tail, 180 ms */
#define NPART        8
/* Root, major third, fifth -- and then the fifth again, 0.8% sharp. Those
 * two beat against each other at about 3 Hz, a cycle every third of a
 * second, and that slow shimmer is what stops a consonant chime sounding
 * like a plain organ chord. The top partial is stretched a little as well,
 * the way a real bell's is. Pitch is C4: the first try at 146.8 Hz was
 * ominous, the second at C5 was too thin. */
static const float par_f[NPART] = { 1.0000f, 1.2599f, 1.4983f, 1.5100f,
                                    2.0000f, 2.5198f, 3.0000f, 4.0400f };
static const float par_a[NPART] = { 1.00f, 0.70f, 0.50f, 0.45f,
                                    0.35f, 0.20f, 0.15f, 0.08f };
/* Decay times matter more than the pitch does. The first set was far too
 * slow -- the fundamental was still at half amplitude after 1.3 s, and what
 * followed was not a strike dying away but a tone being faded out, which is
 * what "droning" sounds like. These fall away by themselves, high partials
 * first, so no fade is needed at the end. */
static const float par_t[NPART] = { 0.40f, 0.34f, 0.30f, 0.30f,
                                    0.22f, 0.17f, 0.13f, 0.09f };

static int16_t sine[256];
static uint32_t phase[NPART], inc[NPART];

enum { G_IDLE, G_SAY, G_SAY_WAIT, G_ALLO, G_ALLO_WAIT, G_GONG, G_PC, G_DONE };
static int   st = G_IDLE;
static int   line;
static uint32_t gong_n;

static void prepare(void)
{
    for (int i = 0; i < 256; i++)
        sine[i] = (int16_t)(32767.0f * sinf(2.0f * (float)M_PI * (i + 0.5f) / 256.0f));
    for (int k = 0; k < NPART; k++) {
        phase[k] = 0;
        inc[k] = (uint32_t)((double)GONG_F0 * par_f[k] * 4294967296.0 / RATE);
    }
    gong_n = 0;
}

void greet_start(void)
{
    prepare();
    st = G_SAY; line = 0;
}

/*  The chime on its own, which is what |PCMTEST wants: the PCM path end to
    end, with no DECtalk in it and nothing uploaded to the sample store.
    LambdaSpeak 3 played a recorded clip here -- 13191 samples of PROGMEM on
    a 64 KB part -- and those are TFM's, so this card synthesises instead. */
void greet_chime(void)
{
    prepare();
    st = G_GONG;
}

/*  &C2. The firmware side of |PCMTEST, and of LS3.ROM's |PCMTEST, which sent
    this byte to a card that had no case for it -- the "does nothing or
    resets" Mike found. ls4_proto declares it weak so the host build, which
    has no PCM hardware, links without it. */
void ls4_pcm_test(void) { greet_chime(); }

static void duet_start(void);           /* the chords under the singing */

/* One DECtalk line per call, and only when the queue will take it, so a
 * full queue costs a tick rather than a stall. */
static int say_next(void)
{
    char buf[128];
    switch (line) {
    case 0:
        /* It sings it.
         *
         * DECtalk's phoneme notation carries a duration and a pitch per
         * phoneme -- [ax<300,20>] is 300 ms at pitch 20 -- and the pitch
         * scale was measured rather than assumed: rendering single vowels
         * at known numbers and reading the fundamental back by
         * autocorrelation gives one semitone per unit, with 8 = G2, 98 Hz.
         * So 20 is G3, 25 is C4, 29 is E4 and 32 is G4.
         *
         * The tune is a major triad climbing through "Speak A I" and
         * resolving back down on "ready" -- G3 G3, C4, E4, G4, E4, C4.
         * DECtalk glides between the notes by itself, which is what stops
         * it sounding like a doorbell.
         *
         * This replaces three attempts at punctuating it as speech. "A. I."
         * put 1.4 s of sentence pause in; "ay eye" was read as the word
         * AYE, so it said "I I"; and [_<250>] fixed the gap but never did
         * sound like anything but a machine pausing. Singing sidesteps the
         * question: every duration is stated outright. */
        if (!dectalk_say(
                "[:phoneme arpabet speak on]"
                "[l<110,20>ae<230,20>m<90,20>b<60,20>d<60,20>ax<190,20>"
                "s<110,25>p<60,25>iy<270,25>k<90,25>"
                "ey<380,29>ay<480,32>"
                "r<90,29>eh<210,29>d<60,25>iy<520,25>]")) return 0;
        duet_start();                   /* the chords come in with the voice */
        break;
    case 1:
        if (!ls4_rtc_say_time(buf, sizeof buf)) { line++; return 1; }
        if (!dectalk_say(buf)) return 0;
        break;
    /*  The date and the temperature used to be cases 2 and 3 here.
     *  ls4_rtc_say_date() and ls4_rtc_say_temp() are still there and the
     *  CLOCK.BAS demo and console 'T' still use them -- it is only the boot
     *  announcement that is shorter. */
    default:
        return -1;                      /* nothing left to queue */
    }
    line++;
    return 1;
}


/*  The ready sequence on PlayCity: the same tune, in chords.
 *
 *  The greeting SINGS "LambdaSpeak A I ready" -- DECtalk's phoneme notation
 *  carries a pitch per phoneme, so the melody is stated outright in the
 *  string above: G3 G3, C4, E4, G4, E4, C4, with every duration given in
 *  milliseconds. Those are the notes doubled here, harmonised as C major
 *  with a bass an octave down, which is why the two halves agree rather
 *  than merely following each other.
 *
 *  Periods are for the 1 MHz CPC clock, f = clock/(16*period):
 *
 *      G2 638   C3 478   E3 379   G3 319   C4 239   E4 190   G4 159
 *      E2 758   C2 956
 *
 *  Amplitudes stay in the low teens on purpose. Each mixer source alone
 *  nearly fills the range before the clip -- speech peaks at 32193 of
 *  32767 -- and the gong is still fading as this starts.
 *
 *  It steps itself from the main loop on a timestamp. Nothing is held and
 *  nothing sleeps, so a console command or |ROM can interrupt it, and the
 *  chips are silenced rather than left sounding: a held chord was the first
 *  version and it got left sounding twice in one evening. */
typedef struct {
    uint16_t top, mid, low;         /* the left chip's three voices */
    uint16_t bass;                  /* the right chip's channel A   */
    uint16_t ms;                    /* how long the syllable sounds */
    uint16_t gap;                   /* and the break after it       */
    uint8_t  amp;
} pc_step_t;

/*  One entry per SYLLABLE, which is the whole reason for the `gap`.
 *
 *  "lam" and "bda" are both G3 in the sung line, so writing them as one
 *  740 ms note -- which is what the first version did -- gives a single long
 *  tone where the voice articulates twice. The chips sustain whatever they
 *  were last told, so two notes at the same pitch only become two notes if
 *  the amplitude drops between them. Hence a short break after each
 *  syllable, and the melody matches the words:
 *
 *      lam  bda  speak    A    I    rea  dy
 *      G3   G3   C4       E4   G4   E4   C4
 *      1    1    1        1    2    1    1      <- the beat
 *
 *  The beat is one 400 ms unit: four even notes, then "I" held for two of
 *  them and "rea-dy" even behind it. Each note sounds for its unit minus the
 *  break, so the break comes out of the note rather than adding to it and
 *  the beat stays even.
 *
 *  Being plain arithmetic rather than taste, the figures are worth stating:
 *  400, 400, 400, 400, 800, 400, 400 ms.
 */
static const pc_step_t ready_seq[] = {
    { 319, 379, 478, 956, 360, 40, 12 },    /* "lam"    G3 over C major */
    { 319, 379, 478, 956, 360, 40, 12 },    /* "bda"    G3 again        */
    { 239, 319, 379, 956, 360, 40, 12 },    /* "speak"  C4              */
    { 190, 239, 319, 758, 360, 40, 12 },    /* "A"      E4, bass to E2  */
    { 159, 190, 239, 638, 760, 40, 13 },    /* "I"      G4, held: two   */
    { 190, 239, 319, 638, 360, 40, 11 },    /* "rea-"   E4              */
    { 239, 319, 478, 956, 400,  0, 10 },    /* "-dy"    C4, back home   */
    { 239, 319, 478, 956, 160,  0,  6 },    /* and ringing out, so it   */
    { 239, 319, 478, 956, 160,  0,  3 },    /* does not stop at a wall  */
};
#define READY_N (sizeof ready_seq / sizeof ready_seq[0])

static uint8_t  pc_i;               /* 1-based; 0 = not running */
static uint8_t  pc_rest;            /* in the break after the syllable */
static uint64_t pc_due;

static void pc_left (uint8_t r, uint8_t v)
{ playcity_bus_write(PC_L_SEL, r); playcity_bus_write(PC_L_WR, v); }
static void pc_right(uint8_t r, uint8_t v)
{ playcity_bus_write(PC_R_SEL, r); playcity_bus_write(PC_R_WR, v); }

static void pc_play(const pc_step_t *s)
{
    const uint8_t a = s->amp;
    const uint8_t h = (uint8_t)(a * 2 / 3);     /* the harmony voices sit  */
    const uint8_t b = (uint8_t)(a * 3 / 4);     /* under the melody        */

    pc_left(7, 0x38);                           /* three tones, no noise   */
    pc_left(0, (uint8_t)(s->top  & 0xFFu)); pc_left(1, (uint8_t)(s->top  >> 8)); pc_left(8,  a);
    pc_left(2, (uint8_t)(s->mid  & 0xFFu)); pc_left(3, (uint8_t)(s->mid  >> 8)); pc_left(9,  h);
    pc_left(4, (uint8_t)(s->low  & 0xFFu)); pc_left(5, (uint8_t)(s->low  >> 8)); pc_left(10, h);

    pc_right(7, 0x3E);                          /* channel A only          */
    pc_right(0, (uint8_t)(s->bass & 0xFFu)); pc_right(1, (uint8_t)(s->bass >> 8));
    pc_right(8, b);
}

/*  Amplitudes to zero without touching the periods: the syllable break. */
static void pc_quiet(void)
{
    pc_left(8, 0); pc_left(9, 0); pc_left(10, 0);
    pc_right(8, 0);
}

/*  ---- the duet: the same chords, WITH the singing ---------------------
 *
 *  ready_seq above plays the tune on its own beat, after the gong. At boot it
 *  now plays under DECtalk instead, and that needs the chords on DECtalk's
 *  clock rather than one of their own.
 *
 *  So the times below are not the phoneme string's durations: they are where
 *  the notes are HEARD, measured by rendering that exact string with the
 *  native DECtalk and tracking its pitch in 10 ms frames. Each note lands
 *  30-50 ms after its nominal time, DECtalk glides between the notes of
 *  "A I" and "I rea-", and the voice goes silent on the stops -- b d, s p,
 *  k, d. The chords change at the middle of each glide and rest where the
 *  voice rests, which is what makes them sound like one performer:
 *
 *      measured  G3 108-437 | G3 567-766 | C4 936-1215 | E4 1285-1694
 *                G4 1764-2163 | E4 2283-2463 | C4 2592-3061  (ms of audio)
 *
 *  Zero is audio_mix_duet_ms()'s onset, the first sample above 1024, which
 *  the same render puts at 28 ms; every figure here is the measured one less
 *  28. The clock is DECtalk samples the mixer has taken, so it cannot drift
 *  against the voice however late core 1 starts singing. */
typedef struct {
    uint16_t on, off;                   /* ms from DECtalk's onset */
    uint16_t top, mid, low, bass;
    uint8_t  amp;
} duet_t;

static const duet_t duet[] = {
    {    0,  420, 319, 379, 478, 956, 12 },     /* "lam"    G3            */
    {  540,  740, 319, 379, 478, 956, 12 },     /* "bda"    G3 again      */
    {  910, 1195, 239, 319, 379, 956, 12 },     /* "speak"  C4            */
    { 1260, 1700, 190, 239, 319, 758, 12 },     /* "A"      E4, glides up */
    { 1700, 2195, 159, 190, 239, 638, 13 },     /* "I"      G4            */
    { 2195, 2435, 190, 239, 319, 638, 11 },     /* "rea-"   E4            */
    { 2540, 3030, 239, 319, 478, 956, 10 },     /* "-dy"    C4, home      */
    { 3030, 3190, 239, 319, 478, 956,  6 },     /* ringing out, so it     */
    { 3190, 3350, 239, 319, 478, 956,  3 },     /* does not stop at a wall */
};
#define DUET_N ((int)(sizeof duet / sizeof duet[0]))

static int      du_next = -1;           /* -1 = not running */
static int      du_cur  = -1;           /* the chord sounding now */
static uint64_t du_started;

static void duet_start(void)
{
    /*  The clock first, as in greet_playcity(): out of reset the chips run at
     *  the Atari ST rate and every chord would be an octave high. */
    playcity_bus_write(PC_CTC0, 0x7Fu);
    playcity_bus_write(PC_CTC0, 0x01u);
    audio_mix_duet_arm();
    du_next    = 0;
    du_cur     = -1;
    du_started = time_us_64();
}

static void duet_stop(void)
{
    playcity_silence();
    audio_mix_duet_end();
    du_next = -1;
    du_cur  = -1;
}

/*  Every tick, whatever the greeting's own state: the duet runs alongside the
 *  SP0256 hand-over rather than inside any one stage of it. */
static void duet_step(void)
{
    if (du_next < 0) return;
    /*  A hard cap, whatever happens. The duet's clock is DECtalk samples
     *  PLAYED, and it stops when DECtalk does: a greeting whose voice ended
     *  before the last chord's time would leave the duet running for ever --
     *  and greet_busy() with it, which is what every flash commit waits on.
     *  The whole greeting is under ten seconds. */
    if (time_us_64() - du_started > 15000000u) { duet_stop(); return; }
    const int32_t ms = audio_mix_duet_ms();
    if (ms < 0) return;                 /* DECtalk has not made a sound yet */
    if (du_cur >= 0 && ms >= duet[du_cur].off) { pc_quiet(); du_cur = -1; }
    if (du_next < DUET_N && ms >= duet[du_next].on) {
        const duet_t *d = &duet[du_next];
        const pc_step_t s = { d->top, d->mid, d->low, d->bass, 0, 0, d->amp };
        pc_play(&s);
        du_cur = du_next++;
    }
    if (du_next >= DUET_N && du_cur < 0) duet_stop();
}

void greet_playcity(void)
{
    /*  Programme the clock first: out of reset the chips run at the Atari ST
     *  rate and the whole tune would come out an octave high. $7F is a CTC
     *  control word saying a time constant follows; 1 selects the CPC's
     *  1 MHz. */
    playcity_bus_write(PC_CTC0, 0x7Fu);
    playcity_bus_write(PC_CTC0, 0x01u);
    pc_i    = 1;
    pc_rest = 0;
    pc_due  = 0;
    st      = G_PC;
}

void greet_tick(void)
{
    duet_step();
    switch (st) {
    case G_IDLE:
    case G_DONE:
        return;

    case G_SAY: {
        const int r = say_next();
        if (r < 0) st = G_SAY_WAIT;
        return;
    }

    case G_SAY_WAIT:
        /*  Hand over once the LAST line has started, so the SP0256 voice comes
         *  in over it. Deliberately overlapping, and it needs saying why,
         *  because this used to try for the opposite.
         *
         *  It waited on dectalk_idle() and called that "let the whole queue
         *  drain, so the two voices do not end up talking across each other".
         *  That did not work, for the reason G_ALLO_WAIT below spells out:
         *  dectalk_idle() means nothing queued and nothing speaking, which
         *  does not mean core 1 has finished pushing its samples. So the
         *  allophones already overlapped the tail -- further on a cold boot,
         *  where core 1 lags with an empty XIP cache and a dictionary coming
         *  off flash, and hardly at all on a warm one. Sequential by
         *  intention, overlapping in practice, and unpredictably so.
         *
         *  Overlapping is the better behaviour: hearing DECtalk and the
         *  SP0256 at once is a demonstration in itself, and it takes a couple
         *  of seconds off the boot. So it is now chosen rather than suffered.
         *  Waiting for the queue to empty -- not for playback to finish --
         *  starts the allophones as the last line begins, which with a clock
         *  fitted is the time.
         *
         *  This is safe where the gong is not. The allophones go through the
         *  SP0256's own queue and the mixer sums the two sources; the gong
         *  writes the DECtalk ring from core 0, which puts two writers on one
         *  head index, and that is why G_ALLO_WAIT still waits for the ring
         *  itself to drain.  */
        if (dectalk_queued() == 0) st = G_ALLO;
        return;

    case G_ALLO:
        /* The same sentence again, in the voice the SSA-1 actually had.
           Hearing them back to back is the demonstration. */
        for (unsigned i = 0; i < sizeof greeting; i++)
            if (!sp0256_speak_push(greeting[i])) break;
        st = G_ALLO_WAIT;
        return;

    case G_ALLO_WAIT:
        /* Both: the allophones finished, AND the DECtalk ring has actually
         * drained.
         *
         * audio_mix_push_dectalk is documented single-producer -- core 1
         * writes it, core 0 reads it -- and the gong below makes core 0 a
         * second writer. dectalk_idle() means "nothing queued and nothing
         * speaking", which does not mean core 1 has finished pushing its
         * last samples; it can still be draining. Starting the gong then
         * puts two writers on one head index.
         *
         * It showed up as a gong that was garbled on the first boot after a
         * flash and clean after a reset -- the first boot being slower,
         * with a cold XIP cache and DECtalk reading its dictionary out of
         * flash, so core 1 lagged far enough to still be writing. Waiting
         * for the ring to empty removes the overlap rather than hoping the
         * timing stays lucky. */
        if (sp0256_speak_idle() &&
            audio_mix_dectalk_space() >= DECTALK_RING_NEARLY_EMPTY)
            st = G_GONG;
        return;

    case G_PC:
        if (time_us_64() < pc_due) return;
        if (pc_i > READY_N) {
            playcity_silence();
            pc_i = 0;
            st   = G_DONE;
            return;
        }
        if (!pc_rest) {
            pc_play(&ready_seq[pc_i - 1]);
            pc_due  = time_us_64() + (uint64_t)ready_seq[pc_i - 1].ms * 1000u;
            pc_rest = 1;
        } else {
            pc_quiet();
            pc_due  = time_us_64() + (uint64_t)ready_seq[pc_i - 1].gap * 1000u;
            pc_rest = 0;
            pc_i++;
        }
        return;

    case G_GONG: {
        /* 256 samples a tick. The envelope is recomputed once per chunk
           rather than per sample -- it moves far too slowly to care -- and
           the partials run off a shared table, so this costs six multiplies
           a sample and no transcendentals at all. */
        int16_t chunk[256];

        /* Ask before pushing. audio_mix_push_dectalk spins when the ring is
           full, and the ring is drained by audio_mix_fill() further down
           this same loop -- so blocking here would stop it ever emptying,
           and the DMA would replay its last buffer indefinitely. That is a
           drone that never ends, which is exactly what it did. */
        const int space = audio_mix_dectalk_space();
        if (space < 32) return;

        const float t = (float)gong_n / RATE;
        float env[NPART];
        for (int k = 0; k < NPART; k++)
            env[k] = par_a[k] * expf(-t / par_t[k]);

        int n = (int)((GONG_SAMPLES - gong_n) < 256u
                      ? (GONG_SAMPLES - gong_n) : 256u);
        if (n > space) n = space;
        for (int i = 0; i < n; i++) {
            float v = 0.0f;
            for (int k = 0; k < NPART; k++) {
                v += env[k] * (float)sine[phase[k] >> 24];
                phase[k] += inc[k];
            }
            /* A few milliseconds of rise, so the strike is a strike and not
               a click; and a tail-out so it does not stop against a wall. */
            /* A few milliseconds of rise so the strike is a strike and
               not a click -- and a raised cosine at the other end.
               Exponential decay never actually reaches zero, so without a
               taper the buffer simply stops and you hear the step. A raised
               cosine arrives at zero with zero slope, which is inaudible;
               a straight line would still leave a corner. */
            const uint32_t s = gong_n + i;
            float g = 0.17f;
            if (s < RATE / 250u) g *= (float)s / (RATE / 250.0f);
            if (s > GONG_SAMPLES - GONG_FADE) {
                const float u = (float)(s - (GONG_SAMPLES - GONG_FADE))
                              / (float)GONG_FADE;
                g *= 0.5f * (1.0f + cosf((float)M_PI * u));
            }
            float o = v * g;
            if (o >  32000.0f) o =  32000.0f;
            if (o < -32000.0f) o = -32000.0f;
            chunk[i] = (int16_t)o;
        }
        audio_mix_push_dectalk(chunk, n);
        gong_n += (uint32_t)n;
        /*  It used to hand over to the PlayCity tune here. The tune now
         *  plays WITH the singing (duet_step), so the gong is the end. The
         *  solo version is still greet_playcity(), for the console. */
        if (gong_n >= GONG_SAMPLES) st = G_DONE;
        return;
    }
    }
}

int greet_busy(void) { return (st != G_IDLE && st != G_DONE) || du_next >= 0; }

/*  Give up on the announcement, for a console command that is about to write
 *  flash.
 *
 *  ld_rom_write() parks core 1 -- which is where DECtalk runs -- for tens of
 *  milliseconds per sector, and the transfer itself sits in the main loop
 *  reading USB, so greet_tick() is not called for the duration either. An
 *  upload started while the greeting is still playing therefore chops it up
 *  and leaves it half said. Harmless, and exactly the sort of thing that
 *  makes a board look broken when it is not. */
void greet_abort(void)
{
    if (du_next >= 0) duet_stop();
    if (st == G_IDLE || st == G_DONE) return;
    if (st == G_PC) { playcity_silence(); pc_i = 0; pc_rest = 0; }
    dectalk_stop();                 /* and the allophone side has nothing to */
    st = G_DONE;                    /* abandon: it is queued, not in flight  */
}
