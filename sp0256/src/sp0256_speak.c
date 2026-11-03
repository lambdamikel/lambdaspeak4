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
/* The last allophone actually handed to the core, so a trailing pause can
   end the sustain -- see the halted branch of sp0256_speak_next_sample(). */
static uint8_t  last_allo = 0xFFu;

void sp0256_speak_init(void)
{
    head = tail = 0;
    last_allo = 0xFFu;               /* nothing spoken yet, so nothing held */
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
/*  How long the chip is left sustaining after an allophone.
 *
 *  All of the sample-looping that used to be here is gone, and so are the four
 *  failed attempts at it, because the premise was wrong. The real SP0256-AL2
 *  does not fall silent when its sequencer halts: recorded off a LambdaSpeak 3
 *  it keeps sounding at near full level, voiced at 108.9 Hz, for as long as it
 *  is left alone -- thirty seconds, measured, with no decay -- and the sustain
 *  carries each allophone's own formants. So there is nothing to invent. The
 *  filter only had to be allowed to keep running, which is sp0256_set_sustain()
 *  in the vendor core.
 *
 *  What remains here is a limit, because authentic means it hums until the next
 *  allophone and that is not always wanted on a card whose mixer is shared with
 *  DECtalk, an Amdrum and a drum machine. 0 is MAME's behaviour, silence at the
 *  halt; SP0256_SUSTAIN_FOREVER is the part's own.  */
#define SP0256_SUSTAIN_FOREVER 0xFFFFFFFFu
#define FADE_SAMPLES  (SP0256_SAMPLE_RATE / 100u)   /* 10 ms, so a bounded
                                                       sustain cannot click */

/*  The default is a bounded hold, not the part's own behaviour.
 *
 *  SUSTAIN_FOREVER is authentic -- measured off a LambdaSpeak 3, thirty
 *  seconds at full level -- but on this card the last allophone of every
 *  utterance then hums until the next one, and Mike heard it as a drone each
 *  time a flash restored the default. 150 ms lets a trailing vowel ring the
 *  way the real part's tail does without reading as a drone while the head
 *  waits for a key. 'o' on the console cycles back to the real behaviour. */
#define SP0256_HOLD_DEFAULT_MS 150u

static uint32_t hold_max = SP0256_HOLD_DEFAULT_MS
                         * SP0256_SAMPLE_RATE / 1000u;  /* in samples */
static uint32_t hold_n;

void sp0256_speak_set_hold_ms(unsigned ms)
{
    hold_max = (ms == 0xFFFFu) ? SP0256_SUSTAIN_FOREVER
                               : (uint32_t)ms * SP0256_SAMPLE_RATE / 1000u;
    hold_n   = 0;
}

unsigned sp0256_speak_hold_ms(void)
{
    return hold_max == SP0256_SUSTAIN_FOREVER
         ? 0xFFFFu : (unsigned)(hold_max * 1000u / SP0256_SAMPLE_RATE);
}

int16_t __not_in_flash_func(sp0256_speak_next_sample)(void)
{
    /* Load the next allophone exactly when the chip raises LRQ, which is what
       the real SSA-1 and DK'tronics driver code does. */
    if (head != tail && (sp0256_getStatus() & LRQ_READY)) {
        last_allo = queue[tail];
        sp0256_sendCommand(queue[tail]);
        tail = (tail + 1u) % SP0256_QUEUE_LEN;
        hold_n = 0;                      /* a new sound; the limit restarts */
    }

    if (!sp0256_halted()) {
        sp0256_set_sustain(1);
        hold_n = 0;
        return (int16_t)sp0256_getNextSample();
    }

    /*  REVERTED 2026-10-21, and worth keeping the account.
     *
     *  "hello" left its OW ringing because HELLO.BAS sent no trailing pause,
     *  and a real part given an allophone and left alone sustains it for
     *  ever -- so the ring was correct. The program wanted a PA5, and it has
     *  one now.
     *
     *  The attempt here was also to make a trailing pause silence the filter,
     *  with `if (last_allo < 5) sp0256_set_sustain(0)`. On the card that
     *  killed speech outright: Amstrad's SSA-1 demo and Roland in Space blinked
     *  their activity LEDs -- so the writes arrived and detection passed --
     *  and said nothing at all. Both use pauses between words, so the first
     *  one silenced the card for good.
     *
     *  The reason is that clearing sustain makes the vendor core's halt
     *  branch return before it does anything else.
     *
     *  That looked like a latent trap in the `hold_n >= hold_max` path below
     *  too, which the default made unreachable -- so when the default became
     *  a bounded hold, the path was tested rather than trusted, and the trap
     *  is not there: host/hold_test speaks, waits four seconds past the hold
     *  with the mixer still pulling, and speaks again at full level, on this
     *  code and on the code before it alike. The difference is that the path
     *  below still calls sp0256_getNextSample() after clearing sustain, which
     *  advances the core, so it leaves halt when the next allophone lands.
     *  The reverted experiment cleared sustain on a pause *mid*-utterance and
     *  did not. `last_allo` is kept because it is the right thing to key on.
     */
    /*  Halted, and the filter is still ringing with the last frame. Let it,
        for as long as this card is configured to. */
    if (hold_max == SP0256_SUSTAIN_FOREVER) {
        sp0256_set_sustain(1);
        return (int16_t)sp0256_getNextSample();
    }
    if (hold_n >= hold_max) {
        sp0256_set_sustain(0);
        return (int16_t)sp0256_getNextSample();      /* zero, by the guard */
    }

    sp0256_set_sustain(1);
    {
        int32_t v = (int16_t)sp0256_getNextSample();
        const uint32_t left = hold_max - hold_n;
        hold_n++;
        if (left < FADE_SAMPLES)         /* ease out, so the cut is silent */
            v = v * (int32_t)left / (int32_t)FADE_SAMPLES;
        return (int16_t)v;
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
