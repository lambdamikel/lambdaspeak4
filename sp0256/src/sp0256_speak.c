/* LambdaSpeak 4, GPL-3. */
#include "sp0256_speak.h"
#include "sp0256_rom.h"
#include "sp0256.h"

#define LRQ_READY 0x8000u   /* ivoice_rd(0) returns lrq; set = ready for ALD */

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
    if (sp0256_speak_queued() >= 2) return 0;
    return (sp0256_getStatus() & LRQ_READY) ? 1 : 0;
}

int sp0256_speak_sby(void)
{
    return sp0256_speak_idle() ? 1 : 0;
}
