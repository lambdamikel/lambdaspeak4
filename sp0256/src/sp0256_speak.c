/* LambdaSpeak 4, GPL-3. */
#include "sp0256_speak.h"
#include "sp0256_rom.h"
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

int16_t sp0256_speak_next_sample(void)
{
    /* Load the next allophone exactly when the chip raises LRQ, which is what
       the real SSA-1 and DK'tronics driver code does. */
    if (head != tail && (sp0256_getStatus() & LRQ_READY)) {
        sp0256_sendCommand(queue[tail]);
        tail = (tail + 1u) % SP0256_QUEUE_LEN;
    }
    return (int16_t)sp0256_getNextSample();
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
