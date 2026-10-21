/* LambdaSpeak 4, GPL-3. */
#include "sp0256_speak.h"
#include "sp0256_rom.h"
#include <stdio.h>
#include "sp0256.h"

#if defined(PICO_ON_DEVICE) || __has_include("pico/time.h")
#include "pico/time.h"
#else
/* The speech core is built for the host test harness too. */
#include <time.h>
static inline uint32_t time_us_32(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000000u + (uint32_t)(ts.tv_nsec / 1000));
}
#define __not_in_flash_func(f) f
#endif

#define LRQ_READY 0x8000u   /* ivoice_rd(0) returns lrq; set = ready for ALD */

/*  How long /LRQ stays high after an ALD write.

    On a real SP0256 /LRQ goes high the instant ALD is loaded and falls again
    once the sequencer has taken the latch -- a hardware event microseconds
    later, not at an allophone boundary. Roland in Space measures exactly
    this, and its timing is what sets the window. Its detection reads the
    status three times:

        idle                    &80   SBY=1, /LRQ low
        ~4 us after the OUT     &40   SBY=0, /LRQ HIGH   -- latch full
        ~25 us after the OUT    &00   SBY=0, /LRQ low    -- latch taken

    (From the T-states: the IN following the OUT is about 12-16 T, and the
    second IN another 93 T behind three LD IX,(nn) delays, at 4 MHz with the
    CPC's bus stretching.) So the window has to outlast the first read and be
    over before the second: 12 us sits in the middle with room on both sides.

    Tying this to the real handoff instead would not work -- that happens in
    sp0256_speak_next_sample(), called at the SP0256 sample rate, so 100 us
    at 10 kHz. Four times too late.  */
/* the number itself lives in the header: the bus layer arms an alarm on it */

/* Not static, and set through an inline in the header: the only caller is the
   bus write ISR, which runs from RAM against a 4 us budget, and a cross-unit
   call there goes through a veneer that lives in flash. */
volatile uint32_t sp0256_ald_us;
volatile uint8_t  sp0256_ald_seen;
volatile uint8_t  sp0256_ald_pending;

static uint8_t  queue[SP0256_QUEUE_LEN];
static volatile uint32_t head, tail;

void sp0256_speak_init(void)
{
    head = tail = 0;
    ivoice_init(sp0256_al2_rom());
}

int sp0256_speak_push(uint8_t allophone)
{
    uint32_t next = (head + 1u) % SP0256_QUEUE_LEN;
    if (next == tail) return 0;
    /* It has arrived; the queue can speak for it from here on. */
    sp0256_ald_pending = 0u;
    queue[head] = allophone;
    head = next;
    return 1;
}

int sp0256_speak_queued(void)
{
    return (int)((head - tail + SP0256_QUEUE_LEN) % SP0256_QUEUE_LEN);
}

int sp0256_speak_idle(void)
{
    return sp0256_speak_queued() == 0 && sp0256_halted();
}

/*  A release tail, for software that feeds allophones slowly.
 *
 *  Amstrad's SSA-1 demo writes one allophone at a time from machine code and
 *  synchronises its mouth graphics to each, so there is a long gap between
 *  them. The chip is genuinely silent in those gaps -- sp0256_micro() only
 *  reaches its HLT once the LPC filter has drained, so nothing is being cut
 *  short, and MAME models the halt as silence too -- but silence between every
 *  allophone is what makes slow output sound chopped up.
 *
 *  So the last of the sound is held a little, which is an invention rather
 *  than emulation and is off by default. The most recent samples are kept and
 *  replayed under a falling envelope while the chip is halted, which sustains
 *  a vowel plausibly because a vowel is periodic. It stops the instant another
 *  allophone arrives, so continuously-fed speech never reaches it.
 *
 *  Tune it by ear: sp0256_speak_set_hold_ms(). Zero restores the chip.  */
/*  Holding a vowel: repeat one pitch period, taken from the body of the
 *  sound, and start the moment the sound stops rather than when the chip does.
 *
 *  Three wrong versions came first and each was wrong about something
 *  different, which is worth recording because the envelope of these
 *  allophones is not what it looks like. Measured on the host renderer at the
 *  chip's own 10 kHz:
 *
 *      EH   full amplitude for 0-50 ms, 1536 at 50 ms, then ZERO to the end
 *      IY   rising to a peak over 50-90 ms, 28672 until 120 ms, then a real
 *           tail at about a fifth of that to 170 ms, then ZERO
 *
 *  So: the sound stops abruptly, and the core then emits silence for a while
 *  before it halts.
 *
 *    - Repeating the last 96 ms before the halt repeats mostly that silence,
 *      which is why a held vowel came out thin and hissy.
 *    - Repeating the loudest 96 ms instead replays the vowel's onset once a
 *      loop: an "e" became "e-e-e-e" rather than "eeee". No window longer
 *      than a pitch period avoids that.
 *    - Repeating one period fixed the re-attack, but starting at the halt
 *      meant starting after the silence had already been heard, so the hold
 *      jumped up in volume out of nowhere.
 *
 *  Hence: watch the level, not the halt flag. When it falls well below the
 *  peak the sound has just reached, the sound is over -- take the last period
 *  from while it was still near that peak, and begin immediately, so there is
 *  no silence in between to jump out of.  */
#define HOLD_HIST   3072u            /* ~307 ms kept                       */
/*  The search range, narrowed to what the part actually does.
 *
 *  40 to 200 samples -- 250 Hz down to 50 Hz -- was a guess, and it cost the
 *  shortest vowels entirely: the search needs window plus maximum lag before
 *  it can say anything, which came to 520 samples, and IH is 46 ms, or 460.
 *  So IH held nothing at all.
 *
 *  Measured, the SP0256-AL2 speaks at a fixed pitch: 91 samples at 10 kHz,
 *  110 Hz, the same for every vowel. 60 to 140 covers 167 Hz down to 71 Hz,
 *  which is ample either side of that, and brings the requirement low enough
 *  for a 46 ms allophone to be held.  */
#define PER_MIN       60u            /* 167 Hz                             */
#define PER_MAX      140u            /* 71 Hz                              */
#define PER_WIN      192u            /* samples the period search looks at */
/*  "Over" = the envelope has fallen below this fraction of the peak.
 *
 *  At 7/10 the hold joined a third of the way down and sounded faint. It can
 *  be much closer to the top without losing the seam: the envelope follower
 *  rises instantly, so during the attack mag, env and peak move together and
 *  nothing triggers, and these allophones hold full amplitude and then simply
 *  stop -- EH is flat at 24576 for 50 ms and zero thereafter. So the earlier
 *  the hold takes over, the louder it is and the less of the chip's own fall
 *  is heard.  */
#define END_NUM       88u             /* of 100                              */
#define END_DEN      100u
#define LOUD_NUM       6u             /* loop from where it was 6/10 of it   */
#define LOUD_DEN      10u

static int16_t  hist[HOLD_HIST];
static uint32_t hist_w;              /* samples recorded, ever              */
static uint32_t hold_max;            /* release length in samples; 0 = off  */
static uint32_t hold_n;              /* how far into the release we are     */
static uint32_t loop_at, loop_len;   /* the one period being repeated       */
static int32_t  loop_g;              /* scale, so it starts at the level
                                        the sound actually left off at      */
static int32_t  peak;                /* the loudest the envelope ever got   */
static int32_t  env;                 /* a peak follower, not a raw sample   */
/*  Where the allophone being held began.
 *
 *  Without this the search could reach back into the previous sound, and did:
 *  an "e" held on its own came out re-attacking, because the window chosen
 *  was the onset of whatever had been spoken before it. The history is only
 *  meaningful back to the last ALD write.  */
static uint32_t hist_base;
/*  Where the history stood when the hold began.
 *
 *  The loop has to be addressed from a fixed point. It was addressed relative
 *  to hist_w, which keeps advancing -- the samples after a sound stops are
 *  still recorded, because the core has not halted yet -- so the "loop" crept
 *  backwards through the history a sample at a time instead of repeating. The
 *  window chosen was loud (88% of the vowel's peak, measured) and what came
 *  out was a fifth of that, which is what sent three versions of this chasing
 *  the wrong thing.  */
static uint32_t hold_ref;
/*  And how much of it the period search needs before it can say anything. */
#define HOLD_MIN   (PER_WIN + PER_MAX + 64u)

void sp0256_speak_set_hold_ms(unsigned ms)
{
    hold_max = (uint32_t)ms * SP0256_SAMPLE_RATE / 1000u;
    hold_n   = 0;
}

unsigned sp0256_speak_hold_ms(void)
{
    return (unsigned)(hold_max * 1000u / SP0256_SAMPLE_RATE);
}

static inline int16_t at(uint32_t back)      /* `back` samples ago */
{
    return hist[(hist_w - back) % HOLD_HIST];
}

/*  Subsampled deliberately -- every second lag, every fourth sample. This
    runs inside the audio callback, once per gap, and a full search would cost
    several sample periods. Being a sample or two out moves the held note by a
    few cents, which is not worth the time.  */
static void choose_loop(uint32_t avail)
{
    const int32_t want = peak * (int32_t)LOUD_NUM / (int32_t)LOUD_DEN;
    const uint32_t limit = avail - PER_WIN - PER_MAX;
    uint32_t lag, best_lag = PER_MIN, back;
    int64_t  best_score = -1;

    /*  Walk back to where the sound was still near its peak, so the hold is
        as loud as the vowel was. IY's own tail is a fifth of its body: loop
        that and the hold is a murmur; skip past it and the hold carries. */
    for (back = 1u; back < limit; back++) {
        const int32_t v = at(back);
        if ((v < 0 ? -v : v) >= want) break;
    }

    /*  Normalised autocorrelation, and getting the normalisation right took
     *  two tries in opposite directions.
     *
     *  Dividing the score by the lag -- to stop a long lag winning merely by
     *  overlapping more signal -- biases the search towards short lags, so it
     *  locked onto a sub-multiple of the real period and the held note came
     *  out sharp. The classic octave error.
     *
     *  Dividing by the energy of the lagged window instead went the other
     *  way: that rewards a lag whose window happens to be *quiet*, because a
     *  small denominator makes a small correlation look excellent. Every
     *  vowel then chose 182 samples, the top of the range, which at 10 kHz is
     *  55 Hz and is nobody's pitch.
     *
     *  So: compare against both energies, which is what makes the measure
     *  scale-free, and require the lagged window to carry a comparable amount
     *  of signal before its score is believed at all.  */
    {
        static int64_t scores[PER_MAX - PER_MIN];
        int64_t e0 = 1;
        uint32_t i;
        for (i = 0; i < PER_MAX - PER_MIN; i++) scores[i] = 0;
        for (i = 0; i < PER_WIN; i += 4u) {
            const int32_t a = at(back + i);
            e0 += (int64_t)a * a;
        }

        /*  Every lag, not every second one.
         *
         *  This stepped by two, on the reasoning that being a sample out
         *  moves the held note by a few cents. The SP0256-AL2 speaks at a
         *  fixed pitch and its period is 91 samples at 10 kHz -- 110 Hz,
         *  measured, the same for every vowel. 91 is odd, so the true period
         *  was never tested: only 90 and 92 were, correlating at about 0.40,
         *  and 182 -- exactly twice 91 -- won at 0.58. The search was
         *  choosing the octave below because it could not see the fundamental.
         *
         *  Subsampling the window is harmless. Subsampling the lag is not. */
        for (lag = PER_MIN; lag <= PER_MAX; lag++) {
            int64_t acc = 0, e1 = 1, score;
            for (i = 0; i < PER_WIN; i += 4u) {
                const int32_t a = at(back + i);
                const int32_t b = at(back + i + lag);
                acc += (int64_t)a * b;
                e1  += (int64_t)b * b;
            }
            if (acc <= 0 || e1 * 4 < e0) continue;   /* too quiet to trust */
            /* acc^2 / (e0*e1) is the squared correlation coefficient, scaled
               to keep it in range; e0 is constant but kept in for clarity. */
            score = (acc / 1024) * (acc / 1024)
                  / ((e0 / 1024) * (e1 / 1024) / 1024 + 1);
            if (score > best_score) { best_score = score; best_lag = lag; }
            if (lag < PER_MAX) scores[lag - PER_MIN] = score;
        }

        /*  And prefer the fundamental over a multiple of it. A true period's
            multiples correlate almost as well -- 182 scored 0.58 against 91's
            0.82 -- so take the shortest lag that is nearly as good as the
            best, which is the fundamental by definition. */
        for (lag = PER_MIN; lag < PER_MAX; lag++)
            if (scores[lag - PER_MIN] * 100 >= best_score * 72) {
                best_lag = lag;
                break;
            }
    }
    loop_len = best_lag;
    loop_at  = back + loop_len;      /* the last whole period before there */
    if (loop_at + loop_len > avail) loop_at = avail - loop_len;

    /*  Match the level the sound left off at.
     *
     *  The loop comes from the body of the vowel, at full amplitude, but the
     *  hold begins once the envelope has fallen below a fraction of the peak
     *  -- so playing the loop as recorded steps the volume up at exactly the
     *  moment it should be continuous. Scaling it to the envelope at that
     *  instant makes the join seamless whatever the threshold is, and the
     *  release envelope then takes it down from there.  */
    {
        uint32_t i, lp = 1;
        for (i = 0; i < loop_len; i++) {
            const int32_t q = at(loop_at + i);
            const uint32_t m = (uint32_t)(q < 0 ? -q : q);
            if (m > lp) lp = m;
        }
        loop_g = (int32_t)(((uint32_t)env << 15) / lp);
        if (loop_g > 32768) loop_g = 32768;
    }
#ifdef SP0256_HOLD_DEBUG
    {   uint32_t i, lp = 0;
        for (i = 0; i < loop_len; i++) {
            const int32_t q = at(loop_at + i);
            if ((uint32_t)(q < 0 ? -q : q) > lp) lp = (uint32_t)(q < 0 ? -q : q);
        }
        fprintf(stderr, "hold: avail=%u peak=%d want=%d back=%u "
                        "len=%u at=%u looppeak=%u\n",
                (unsigned)avail, (int)peak, (int)want, (unsigned)back,
                (unsigned)loop_len, (unsigned)loop_at, (unsigned)lp);
    }
#endif
}

int16_t sp0256_speak_next_sample(void)
{
    int16_t v = 0;

    /* Load the next allophone exactly when the chip raises LRQ, which is what
       the real SSA-1 and DK'tronics driver code does. */
    if (head != tail && (sp0256_getStatus() & LRQ_READY)) {
        sp0256_sendCommand(queue[tail]);
        tail = (tail + 1u) % SP0256_QUEUE_LEN;
        hist_base = hist_w;          /* a new sound; forget the last one */
        peak      = 0;
        env       = 0;
    }

    if (!sp0256_halted()) {
        int32_t mag;
        v = (int16_t)sp0256_getNextSample();
        hist[hist_w % HOLD_HIST] = v;
        hist_w++;

        /*  An envelope, not the sample itself.
         *
         *  Comparing the raw sample against a threshold cannot work: a
         *  periodic waveform crosses zero every half period, so the test
         *  fired within the first period of the vowel and the hold began in
         *  the middle of its body. The follower rises instantly and falls
         *  about a quarter-folding per 25 ms -- slower than the longest pitch
         *  period here, so a zero crossing cannot trip it, and fast enough
         *  that the end of a sound is noticed in about 30 ms.
         *
         *  `peak` is then a true maximum of that envelope over this
         *  allophone. It used to decay, and over IY's 175 ms that let it fall
         *  by nearly half, sliding the "still loud" threshold down into the
         *  allophone's own quiet tail so the hold sustained that at a fifth
         *  of the level. Nothing needs the decay now that both are cleared at
         *  each ALD write.  */
        mag = v < 0 ? -v : v;
        env -= (env >> 8) + 1;
        if (mag > env)  env  = mag;
        if (env > peak) peak = env;
        mag = env;

        /* Still sounding? Then nothing to hold, and the hold restarts next
           time. A level test, not sp0256_halted(): the core goes quiet well
           before it halts, and waiting for the flag means the silence has
           already been heard. */
        if (mag * (int32_t)END_DEN > peak * (int32_t)END_NUM) {
            hold_n = 0;
            return v;
        }
    } else {
        (void)sp0256_getNextSample();        /* keep the core's own timing */
    }

    {
        /*  Only what this allophone produced, and only if there is enough of
            it to find a period in. A short allophone is barely 550 samples,
            where an earlier version of this wanted the whole 3072-sample
            history to be full before it would do anything -- so holding a
            single vowel did nothing at all, and holding one after several
            others looped the wrong sound. */
        const uint32_t avail = (hist_w - hist_base) < HOLD_HIST
                             ? (hist_w - hist_base) : HOLD_HIST;

        if (!hold_max || avail < HOLD_MIN || hold_n >= hold_max) return v;

        if (hold_n == 0) {
            if (peak < 512) return v;        /* nothing worth holding */
            hold_ref = hist_w;
            choose_loop(avail);
        }
    }

    {
        const uint32_t back = loop_at + (loop_len - 1u)
                                      - (hold_n % loop_len);
        const int32_t  smp  = hist[(hold_ref - back) % HOLD_HIST];
        int32_t g;

        /*  Loud, then fading: flat for the first third so it is held rather
            than immediately dying, then falling as the square of the time
            left, which reaches exactly zero and cannot click. */
        if (hold_n * 3u < hold_max) {
            g = 32768;
        } else {
            const uint32_t span = hold_max - hold_max / 3u;
            const uint32_t left = hold_max - hold_n;
            g = (int32_t)((left * left * 32768u) / (span * span));
            if (g > 32768) g = 32768;
        }

        hold_n++;
        return (int16_t)(((smp * loop_g) >> 15) * g >> 15);
    }
}

int sp0256_speak_lrq(void)
{
    /* A real SP0256 drops /LRQ as soon as its ALD latch is free, which is
     * while the current allophone is still being spoken -- so the driver
     * always has the next one loaded and playback runs continuously.
     *
     * This used to report "cannot accept" whenever the queue held anything
     * at all, on the reasoning that it would make the CPC see one
     * continuous utterance. It does the opposite: the driver cannot load
     * ahead, so it waits for each allophone to finish, notices, and only
     * then sends the next. The gap between every pair of allophones is
     * audible, and |SAY out of DKSPEECH.ROM came out chopped up.
     *
     * One in flight and one pending is what the chip does, so that is what
     * is reported here. */
    /* The latch is full for a few microseconds after the write, whatever the
       queue looks like. Without this the queue is the only model of the ALD
       register, and a caller that writes and immediately polls -- which is
       what the real chip's handshake invites -- sees "ready" and concludes
       its write went nowhere. */
    if (sp0256_ald_seen &&
        (time_us_32() - sp0256_ald_us) < SP0256_ALD_LATCH_US) return 0;

    return sp0256_speak_lrq_nolatch();
}

/* The same question with the latch window ignored: what /LRQ will read once
   the latch has been taken. */
int sp0256_speak_lrq_nolatch(void)
{
    if (sp0256_speak_queued() >= 2) return 0;
    return (sp0256_getStatus() & LRQ_READY) ? 1 : 0;
}

/*  Is the ALD latch busy, and is a write still on its way to the queue?
 *
 *  Exposed because the DECtalk-based emulation modes need the same two
 *  answers. They do not go through the allophone queue at all -- they buffer
 *  into ls4_proto's allo_buf and speak through DECtalk -- but the CPC polls
 *  them through the same port with the same three-read handshake, so they need
 *  the same notion of "written microseconds ago" that the queue cannot give. */
int sp0256_ald_latch_active(void)
{
    return (sp0256_ald_seen &&
            (time_us_32() - sp0256_ald_us) < SP0256_ALD_LATCH_US) ? 1 : 0;
}

int sp0256_ald_outstanding(void) { return sp0256_ald_pending ? 1 : 0; }

int sp0256_speak_sby(void)
{
    /*  A chip that was handed an allophone microseconds ago is not in
     *  standby, even though the allophone has not reached the queue yet.
     *
     *  This used to be the queue alone, and the queue is filled by the main
     *  loop out of the write watcher's ring -- so for the first few
     *  microseconds after a write, with the allophone still in that ring,
     *  this reported "idle". The main loop would then compute the idle byte,
     *  find it different from what the write interrupt had just put in the
     *  read FIFOs, and overwrite it. Roland in Space reads 2 to 4 us after
     *  its write and was handed bf, meaning idle, where it wanted 40. It
     *  concluded nothing had reacted and never spoke -- intermittently,
     *  depending on whether a main-loop pass fell in that window, which is
     *  why a first run failed and a second or third worked.
     *
     *  The latch window is the authority on this, not the queue: it is set
     *  by the interrupt that sees the write, at the moment it happens.  */
    if (sp0256_ald_seen &&
        (time_us_32() - sp0256_ald_us) < SP0256_ALD_LATCH_US) return 0;
    if (sp0256_ald_pending) return 0;

    return sp0256_speak_idle() ? 1 : 0;
}
