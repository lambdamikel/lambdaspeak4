/*  opl_dev.c -- the OPL3's ports, its write queue and its place in the mix.
 *  LambdaSpeak 4, GPL-3. See opl_dev.h; the sound itself is opl3.c. */
#include <string.h>
#include "opl_dev.h"
#include "opl3.h"
#include "ls4_hot.h"

#ifdef PICO_ON_DEVICE
#include "hardware/sync.h"
#include "hardware/timer.h"
#define BARRIER() __dmb()
#define NOW()     (timer_hw->timerawl)
#else
#define BARRIER() ((void)0)
#define NOW()     0u
#endif

/*  In .data although it starts empty. rom_hw.c's 128 KB of ROM images must start
 *  on a 16 KB boundary and the linker puts them first in .bss, so whatever
 *  .data leaves of the last 16 KB before them is lost. The FM code took .data
 *  over a boundary and opened such a hole; the OPL3's tables go into it, and
 *  the heap, which DECtalk needs, keeps its size. 'M' on the console reports it. */
#define OPL_HOLE LS4_HOT_DATA

/*  A write as the interrupt saw it. A register and its value take a Z80 two
 *  OUTs, 8 us at the very least, so this is 8 ms of a CPC doing nothing else
 *  -- longer than DECtalk ever keeps core 1 from coming round. */
/*  Four bytes each, since DECtalk needs the memory: the time in units of 16 us
 *  above, then 9 bits of register and 8 of value. 15 bits of time go round
 *  every half second, so a write is told from the past as long as core 1 is
 *  not a quarter of a second behind; a flash sector costs it 50 ms. Register
 *  &1FF does not exist on the chip and stands for a reset. */
#define OQ 1024u
#define R_RESET 0x1FFu
#define T_OF(us)   (((us) >> 4) << 17)
#define ENTRY(us, reg, v) (T_OF(us) | (uint32_t)(reg) << 8 | (v))
static OPL_HOLE uint32_t oq[OQ];
static volatile uint32_t oq_in, oq_out;
static uint8_t  sel[2];
static volatile bool enabled = true;

/*  The ring between the cores. The mixer empties 256 samples in one burst per
 *  output buffer, every 11.6 ms; the sound is made evenly. LEAD is the silence
 *  put in front when it starts: a burst leaves at least LEAD - 256, 17 ms, for
 *  core 1 to be busy with something else. Measured on the card, 2026-12-23: it
 *  gets 20 ms behind while DECtalk starts a sentence over the Canon, 29 over
 *  all 36 operators, and catches up with no sample missing. */
#define RING 1024u
#define LEAD 640u
static OPL_HOLE int16_t ring[RING];
static volatile uint32_t r_in, r_out;
static volatile bool running;

/*  Quarters. A channel at full level is +-8191 out of opl3.c; tunes run three
 *  or four of those together, plus drums at twice that. */
#define OPL_GAIN_Q2 3

static uint32_t due;            /* when the next block's time begins, us */
static uint32_t due_frac;       /* ... and hundredths: a block is 181.44 us exactly */
static uint32_t quiet;          /* blocks since it last made a sound */

static opl_stats_t st;

void opl_dev_init(void)
{
    opl3_init();
    oq_in = oq_out = r_in = r_out = 0;
    running = false;
}

void opl_dev_enable(bool on)
{
    if (!on) opl_bus_reset(NOW());
    enabled = on;
}

static inline void LS4_HOT(put)(uint32_t t, uint16_t reg, uint8_t v)
{
    const uint32_t in = oq_in;
    if (in - oq_out >= OQ) { st.lost++; return; }
    oq[in % OQ] = ENTRY(t, reg, v);
    BARRIER();
    oq_in = in + 1u;
}

/*  From the bus interrupt: SRAM only, and short. */
void LS4_HOT(opl_bus_write)(uint16_t addr, uint8_t d, uint32_t now_us)
{
    if (!enabled) return;
    const unsigned bank = (addr >> 1) & 1u;             /* C4/C5: 0, C6/C7: 1 */
    if (!(addr & 1u)) { sel[bank] = d; return; }
    if (bank && sel[1] == 0xFFu) return;                /* R_RESET is ours */
    put(now_us, (uint16_t)(bank << 8 | sel[bank]), d);
    st.writes++;
}

void LS4_HOT(opl_bus_reset)(uint32_t now_us)
{
    /*  Nothing to reset, nothing to wake: AMSDOS does this at every boot. */
    if (running || oq_in != oq_out) put(now_us, R_RESET, 0);
}

static void LS4_HOT(apply)(uint32_t w)
{
    const unsigned reg = (w >> 8) & 0x1FFu;
    if (reg == R_RESET) opl3_reset();
    else                opl3_write(reg, (uint8_t)w);
}

void LS4_HOT(opl_service)(uint32_t now)
{
    if (!running) {
        if (oq_in == oq_out) return;
        /*  The first write in a while: start the clock now. It is microseconds
         *  old, since this is what core 1 does when it does nothing. */
        due = now;
        due_frac = 0;
        quiet = 0;
        for (uint32_t i = r_in - r_out; i < LEAD; i++) ring[r_in++ % RING] = 0;
        BARRIER();
        running = true;
    }
    const uint32_t t0 = NOW();
    unsigned made = 0;
    /*  A block is made once its time is over, so every write in it is known. */
    while ((int32_t)(now - due) >= 182) {
        const uint32_t late = now - due - 181u;
        if (late > st.late_max_us) st.late_max_us = late;
        due += 181u;
        due_frac += 44u;
        if (due_frac >= 100u) { due_frac -= 100u; due++; }
        while (oq_out != oq_in) {
            BARRIER();
            const uint32_t w = oq[oq_out % OQ];
            if ((int32_t)((w & ~0x1FFFFu) - T_OF(due)) > 0) break;
            apply(w);
            oq_out++;
        }
        if (r_in - r_out > RING - OPL3_OUT) { st.skipped++; continue; }
        int32_t o[OPL3_OUT];
        opl3_block(o);
        for (unsigned i = 0; i < OPL3_OUT; i++) {
            const int32_t s = (o[i] * OPL_GAIN_Q2) >> 2;
            const int32_t v = s > 32767 ? 32767 : s < -32768 ? -32768 : s;
            if (v > st.peak) st.peak = v; else if (-v > st.peak) st.peak = -v;
            ring[(r_in + i) % RING] = (int16_t)v;
        }
        BARRIER();
        r_in += OPL3_OUT;
        st.blocks++;
        /*  Silent for a quarter of a second, and nothing on its way: stop, and
         *  give core 1 and the mixer their time back. */
        if (++quiet >= 1378u) {
            if (opl3_active()) quiet = 0;
            else if (oq_in == oq_out) { running = false; break; }
        }
        /*  Long behind, after DECtalk or a flash write: catch up a few blocks
         *  at a time, so that whoever called gets its turn. */
        if (++made >= 16u) break;
    }
    const uint32_t dt = NOW() - t0;
    st.busy_us += dt;
    if (dt > st.busy_max_us) st.busy_max_us = dt;
}

int16_t LS4_HOT(opl_mix)(void)
{
    const uint32_t out = r_out;
    if (out == r_in) { if (running) st.dry++; return 0; }
    BARRIER();
    const int16_t v = ring[out % RING];
    r_out = out + 1u;
    return v;
}

void opl_dev_stats(opl_stats_t *s)
{
    *s = st;
    memset(&st, 0, sizeof st);
    s->enabled = enabled;
    s->running = running;
}
