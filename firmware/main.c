/* LambdaSpeak 4 firmware.  GPL-3.
 *
 * Core 0 watches the CPC bus and dispatches control bytes; core 1 runs DECtalk.
 * DECtalk, the SP0256, LambdaDrum and PlayCity are mixed digitally, Amdrum sets
 * the PWM directly, and all of it leaves on one pin (GP32) -- which is what
 * removes LambdaSpeak 3's summing op-amp and its ten-way routing DIP switch.
 */
#include <stdio.h>
#include <malloc.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/bootrom.h"
#include "hardware/clocks.h"
#include "sp0256_speak.h"
#include "sp0256_rom.h"
#include "audio_mix.h"
#include "ls4_proto.h"
#include "ls4_serial.h"
#include "allophone_map.h"
#include "cpc_bus.h"
#include "dectalk_speak.h"
#include "greet.h"
#include "lambdadrum.h"
#include "playcity.h"
#include "opl_dev.h"
#include "opl_demo.h"
#include "fdc.h"
#include "flashdisc.h"
#include "drum_kit.h"
#include "ls4_rtc.h"
#include "rom_emu.h"
#include "hangrec.h"
#include "hardware/psram.h"     /* which module is actually fitted */
#include "hardware/sync.h"
#include "pico/multicore.h"
#include "hardware/structs/systick.h"

static volatile float loop_us;

/*  Where the main loop's time goes.
 *
 *  `loop_us` above is a MEAN over 200,000 passes, and the mean is the wrong
 *  statistic for this bus. A CPC read starves on one long pass, not on a high
 *  average: the budget is 10.25 us -- the period of the Z80's fastest
 *  `in a,(c)` loop, 41 T-states at 4 MHz -- and a single pass past it loses a
 *  byte. Six channels of PlayCity took the mean from 10.8 to 13.7 us, which
 *  said the card was over budget without saying which of the eleven things
 *  this loop does to blame, so the fix was guesswork.
 *
 *  This keeps the worst pass and attributes it to a stage. Disc emulation is
 *  what makes it necessary: AMSDOS reads &FB7E 63,851 times for one CAT, out
 *  of a ROM this card is also serving, so it cannot hide behind software that
 *  banks us out the way an Arkos replayer does.
 *
 *  SysTick rather than time_us_32(), because 1 us resolution cannot divide an
 *  11 us pass into stages. It is a 24-bit DOWN counter at the core clock --
 *  6.7 ns a tick at 150 MHz, wrapping every 112 ms -- it belongs to this core
 *  alone, and nothing else in the firmware or the SDK uses it.
 *
 *  Armed from the console and self-stopping, because a profiler that runs for
 *  ever perturbs what it measures: this costs a counter read per stage. */
enum { PF_CONSOLE, PF_BUS, PF_TICKS, PF_COMMIT, PF_PROTO, PF_AUDIO, PF_N };

static const char *const pf_name[PF_N] = {
    "console (USB stdio)",
    "cpc_bus_poll",
    "serial + act + greet + drum",
    "flash commit + rom_hw_poll",
    "ls4_proto + LEDs",
    "audio_mix_fill",
};

static struct {
    uint32_t left;                  /* passes still to record; 0 is off */
    uint32_t passes;
    uint64_t sum[PF_N];
    uint32_t max[PF_N];             /* cycles */
    uint64_t pass_sum_all;
    uint32_t pass_max, pass_cur;
    uint32_t over;                  /* passes past the 10.25 us budget */
    uint32_t hist[8];               /* 2 us a bucket, the last one open */
    uint32_t cyc_us;                /* core cycles in a microsecond */
} pf;

static uint32_t pf_mark;

/*  The counter counts DOWN, so elapsed is (then - now) masked to 24 bits --
 *  which also makes the wrap come out right without a branch. */
#define PF_TICK() (systick_hw->cvr)
#define PF_ELAPSED(then, now) (((then) - (now)) & 0x00FFFFFFu)

#define PF_STAGE(which)                                                      \
    do { if (pf.left) {                                                       \
        const uint32_t pf_t = PF_TICK();                                      \
        const uint32_t pf_d = PF_ELAPSED(pf_mark, pf_t);                      \
        pf.sum[which] += pf_d;                                                \
        if (pf_d > pf.max[which]) pf.max[which] = pf_d;                       \
        pf.pass_cur += pf_d;                                                  \
        pf_mark = pf_t;                                                       \
    } } while (0)

static void pf_arm(uint32_t passes)
{
    memset(&pf, 0, sizeof pf);
    pf.cyc_us = (uint32_t)(clock_get_hz(clk_sys) / 1000000u);
    systick_hw->rvr = 0x00FFFFFFu;
    systick_hw->cvr = 0;            /* any write clears it and reloads RVR */
    systick_hw->csr = 0x5u;         /* enable, core clock, no interrupt */
    pf.left = passes;
    printf("loop: profiling %u passes (about %u ms) -- keep doing "
           "whatever you want measured\n",
           (unsigned)passes, (unsigned)(passes * 11u / 1000u));
}

static void pf_report(void)
{
    const double c = (double)pf.cyc_us;
    unsigned i;

    printf("\nloop profile: %u passes, %u cycles/us\n",
           (unsigned)pf.passes, (unsigned)pf.cyc_us);
    puts(  "  stage                          mean us   worst us");
    for (i = 0; i < PF_N; i++)
        printf("  %-28s %7.2f    %7.2f\n", pf_name[i],
               (double)pf.sum[i] / (double)pf.passes / c,
               (double)pf.max[i] / c);
    printf("  %-28s %7.2f    %7.2f\n", "WHOLE PASS",
           (double)pf.pass_sum_all / (double)pf.passes / c,
           (double)pf.pass_max / c);

    /*  The number that decides whether a disc controller can live here. One
     *  pass past the budget is one byte the CPC did not get. */
    printf("  passes past the 10.25 us budget: %u of %u (%.2f%%)\n",
           (unsigned)pf.over, (unsigned)pf.passes,
           100.0 * (double)pf.over / (double)pf.passes);
    puts(  "  pass length:");
    for (i = 0; i < 8; i++) {
        if (!pf.hist[i]) continue;
        if (i < 7) printf("    %2u-%2u us  %8u\n", i * 2u, i * 2u + 2u,
                          (unsigned)pf.hist[i]);
        else       printf("      14+ us  %8u\n", (unsigned)pf.hist[i]);
    }
}

/*  Called once per pass, after the last stage. */
static void pf_pass_end(void)
{
    uint32_t us2;
    if (!pf.left) return;
    pf.passes++;
    pf.pass_sum_all += pf.pass_cur;
    if (pf.pass_cur > pf.pass_max) pf.pass_max = pf.pass_cur;
    /*  10.25 us in cycles, without floating point in the hot path. */
    if (pf.pass_cur * 100u > pf.cyc_us * 1025u) pf.over++;
    us2 = pf.pass_cur / (pf.cyc_us * 2u);
    pf.hist[us2 > 7u ? 7u : us2]++;
    pf.pass_cur = 0;
    if (--pf.left == 0) pf_report();
}
#include "ls4_leds.h"

void rom_hw_init(void);
void rom_hw_debug(void);
void led_hw_init(void);
void rom_hw_poll(void);

/* Audio sits above the bus pins. GP16 -- the obvious default -- is A8: the
   address bus runs GP8..GP23, so a PWM output there would fight the address
   buffer. RP2350B has 48 GPIO, so audio and everything else that is not the
   CPC bus lives from GP32 up. */
#ifndef AUDIO_GPIO
#define AUDIO_GPIO 32
#endif

/* Platform bindings for the protocol layer's weak hooks. */
int  ls4_speak_line(const char *text) { return dectalk_say(text) ? 1 : 0; }
void ls4_speak_stop(void)             { dectalk_stop(); }
int  ls4_speak_idle(void)             { return dectalk_idle() ? 1 : 0; }

/*  What the allophone modes actually hand to DECtalk. Off by default: it is
    one printf per utterance on the loop that services the bus. */
bool ls4_line_trace;
void ls4_proto_trace_line(const char *line)
{
    if (ls4_line_trace) printf("dectalk: %s\n", line);
}

/*  Which module is actually fitted?
 *
 *  docs/board.md's BOM says a Core2350B with 0 MB of PSRAM -- "the honest
 *  choice here, since this design keeps everything in flash and never touches
 *  PSRAM" -- but the photograph of board 1's module shows two SOIC-8s: a
 *  PY25Q128HA, which is the 16 MB flash, and an EMI7016MSMI, which can only
 *  be PSRAM. Nobody wrote down which variant was ordered, and disc emulation
 *  is the thing that would want to know: a mounted image in PSRAM has no wear
 *  limit and no erase stall, where flash has both.
 *
 *  So ask the chip. 0x9F is read-ID; byte 5 of the reply is the Known Good
 *  Die marker and byte 6 encodes the density.
 *
 *  The SDK's mapping knows only APS6404 and ISSI, which answer KGD 0x5D, so
 *  its weak hook is overridden here to keep the raw bytes whatever they are.
 *  An unrecognised manufacturer then reports its ID rather than silently
 *  reading as "no PSRAM fitted" -- the one wrong answer that would look
 *  exactly like the right one.  */
static volatile uint8_t psram_kgd, psram_eid;
static volatile int     psram_answered;

size_t psram_eid_to_size(uint8_t kgd, uint8_t eid)
{
    psram_kgd = kgd; psram_eid = eid; psram_answered = 1;
    if (kgd != 0x5Du) return 0;          /* not a die this mapping knows */
    switch (eid >> 5) {
        case 0: return 2u  * 1024 * 1024;
        case 1: return 4u  * 1024 * 1024;
        case 2: case 3: return 8u * 1024 * 1024;
        case 4: return 16u * 1024 * 1024;
        default: return eid == 0x26u ? 8u * 1024 * 1024 : 0;
    }
}

/*  What PSRAM the card has, now that it is enabled at boot.
 *
 *  This replaces a probe that put GP47 into its XIP CS1 function, asked the
 *  chip for its ID and put the pin back -- which needed the CPC off the bus
 *  and both cores parked, because talking to the QMI means leaving XIP. None
 *  of that applies now: the runtime init has already done the detection
 *  before main(), the mapping is live, and re-running the probe would take
 *  the pin off the QMI and break it. So this just reports, costs nothing and
 *  can be pressed at any time.
 *
 *  The CS pin is named at compile time (PICO_PSRAM_CS_PIN=47) rather than
 *  auto-detected, because the SDK's CS search walks GP0, GP8, GP19 and GP47
 *  and the first two are this board's D0 and A0.  */
static void psram_probe(void)
{
    const size_t n = psram_get_size();

    if (!psram_is_available() || !n) {
        puts("psram: none detected on GP47 at boot -- the disc image has "
             "nowhere to live, and the FDC will report an empty drive");
        return;
    }
    printf("psram: %u bytes fitted -- %u MB, mapped and writable\n",
           (unsigned)n, (unsigned)(n >> 20));
    printf("psram: GP47 read-ID gave KGD %02x EID %02x\n",
           psram_kgd, psram_eid);
    printf("psram: disc in the drive -- %s\n", fdc_image_status());
    /*  The heap is DECtalk's, and running out of it does not fail politely:
     *  the SDK's malloc panics, and the card hangs at boot (2026-12-23). */
    {
        extern char __end__, __HeapLimit;
        const struct mallinfo mi = mallinfo();
        printf("heap: %d bytes in use, %d at most so far, of %d\n", (int)mi.uordblks,
               (int)mi.arena, (int)(&__HeapLimit - &__end__));
        unsigned used, room;
        dectalk_stack(&used, &room);
        printf("core 1 stack: %u bytes at most so far, of %u\n", used, room);
    }
}

int main(void)
{
    /* No clock clamp any more. pico_audio_pwm forced 96 MHz because its PIO
       program assumes a 48 MHz PIO clock; the mixer paces its own DMA from
       clk_sys, so the chip runs at full speed and DECtalk gets the benefit. */
    stdio_init_all();

    /* GP47 is the PSRAM chip select, and it is NOT parked here any more.
 
       It used to be driven high as a plain GPIO, because the design kept
       everything in flash and never enabled PSRAM -- and an unenabled PSRAM
       with a floating select can select itself at random and fight the flash
       on the shared QSPI data lines. Driving it high deselected it for good.
 
       The disc image needs PSRAM, so the QMI now owns that pin: the SDK's
       runtime init puts it in its XIP CS1 function before main() runs, which
       is strictly better than holding it high -- the select is actively
       driven every cycle rather than merely parked. Calling gpio_init() on it
       here would take it back off the QMI and break the mapping, which is why
       those three lines are gone rather than moved.
 
       GP47 is not linked to BOOTSEL, whatever R11 is: a spare module reads
       0.69 MOhm between the two pads (2026-11-12). */
    hangrec_init();         /* first: a hang from here on is written down */
    ls4_proto_reset();
    audio_mix_init(AUDIO_GPIO);
    cpc_bus_init();
#ifndef NO_ROM_EMU
    rom_hw_init();
    ld_rom_init();          /* loads the saved slot-to-ROM-number map */
#else
    puts("ROM emulation COMPILED OUT -- bisecting the Parados fault");
#endif
    led_hw_init();
    /* Before DECtalk, which takes a moment to come up: the sweep is the only
       thing that says "just started" as opposed to "has been sitting here",
       and it proves all ten segments on the way past. */
    ls4_leds_startup();
    dectalk_init();

    printf("LambdaSpeak 4: SP0256 + Amdrum + DECtalk + drum + ROM, %u MHz\n",
           (unsigned)(clock_get_hz(clk_sys) / 1000000));
#ifdef LS4_CPC_664_6128
    puts("  built for the CPC 664/6128: the machine's own disc controller "
         "answers &FB7E; the card's is a Vortex one at &FBF6, for VDOS 2.11");
#endif

    /*  LambdaDrum's output rate, which nothing was setting.
     *
     *  ld_init() was never called from the firmware, so out_rate kept its
     *  file-scope default of 11025 while the mixer consumes at 22050. The
     *  voice increment is (rate << 16) / out_rate, so every sample would have
     *  played exactly an octave sharp and half as long. The host renderer
     *  cannot catch this -- drum_demo calls ld_init() with its own rate -- and
     *  docs/stage5-lambdadrum.md explains that the mixer runs at 22050
     *  *because* of LambdaDrum, which makes the omission easy to miss and
     *  worth a comment rather than a silent one-liner.  */
    ld_init(AUDIO_MIX_RATE);

    /*  The disc controller, write half. No image yet, so the drive is
     *  empty -- which upd765.c answers correctly rather than
     *  undefinedly. See fdc.h for why the read half is not here.  */
    fdc_init();
    flashdisc_init();       /* GO as it was left, and the disc it held */

    /*  And the sample table, which note mode cannot work without. The sample
     *  data has always survived a power cycle, sitting in flash; what it said
     *  about itself did not, so a perfectly good kit looked empty after a
     *  reset. */
    { const int n = ld_table_load();
      if (n) printf("drum: sample table restored, %d entries\n", n); }

    greet_start();          /* plays out through the loop below */
    puts("console -- one key, no Enter. README.md has the full table.");
    puts("  bus    'd' dump   'h' replay the handshake   'c' re-arm the trace");
    puts("  audio  'a' probe  'o' cycle the SP0256 sustain");
    puts("         'C' the PlayCity ready sequence, chords and bass");
    puts("  opl3   'OPT' play the Canon, 'OPX' stop, 'OPS' statistics");
    puts("         'OP0' 'OP1' ignore or take &FFC4-&FFC7   'OPL' full load");
    puts("  drum   'k' build a kit  't' beat  'y' scale  'u' timing");
    puts("         '0'-'9' hit that sample  'KIT' receive a kit over USB");
    puts("  serial 's' UART report (funcsel 11 or it sends nothing)");
    puts("         'S' MP3 reset and play track 1  'X' stop");
    puts("         'P' pause  'p' resume  '<' '>' previous and next");
    puts("  speech 'v' cycle the &ED/&EC allophone timing");
    puts("         'l' print every DECtalk line the card builds");
    puts("  rom    'n' the slots  'QS' fast ROM select on/off");
    puts("  disc   'F' what the FDC has been sent   'GO' answer its reads");
    puts("         'VX' controller at &FBF6 (Vortex, VDOS) or &FB7E (Amstrad)");
    puts("         'N'<slot><num> renumber a slot (255 = silent)");
    puts("         'DSK' upload a .dsk into PSRAM   'M' PSRAM fitted");
    puts("  other  'f' profile the main loop -- worst pass, and where it went");
    puts("         'n' ROM slots  'T' clock  'ROM' upload a ROM  'BL' bootsel");

    uint32_t loops = 0, loop_t0 = to_ms_since_boot(get_absolute_time());
    for (;;) {
        hangrec_main_hb++;
        /* How fast the loop actually goes round. It matters because the ROM
           select is handled here, in software, while the CPC reads the ROM
           microseconds after asking for it. */
        if (++loops >= 200000u) {
            const uint32_t now = to_ms_since_boot(get_absolute_time());
            loop_us = (now - loop_t0) * 1000.0f / (float)loops;
            loops = 0; loop_t0 = now;
        }
        if (pf.left) { pf_mark = PF_TICK(); pf.pass_cur = 0; }
        {   /* A console, because bringing the bus up without one means
               guessing.
 
               "Non-blocking, so it costs the bus nothing" was wrong, and the
               profiler said so: getchar_timeout_us(0) was the LARGEST stage
               of the loop at 4.01 us of a 14.42 us pass, with a worst case of
               293 us. It takes the stdio lock and walks the driver list on
               every pass -- 83,000 times a second, to notice a key a human
               pressed.
 
               So look once a millisecond. A keypress is still answered in
               well under the time it takes to lift a finger, and the
               multi-character sequences below are unaffected: 'ROM', 'KIT'
               and 'BL' read their remaining bytes inline with a one-second
               timeout, not through this poll. USB itself does not depend on
               us calling in -- the SDK services TinyUSB from its own timer.  */
            static uint32_t con_at;
            const uint32_t con_now = time_us_32();
            int c = PICO_ERROR_TIMEOUT;
            if ((uint32_t)(con_now - con_at) >= 1000u) {
                con_at = con_now;
                c = getchar_timeout_us(0);
            }
            if (c == 'd') cpc_bus_debug();
            /*  Speak one line, so the DECtalk path can be driven from here
                instead of from a CPC. |SAY speaks on alternate calls and
                resets the card in between -- and because the CPC executes
                out of this card's emulated ROM, a reset takes the CPC down
                with it, screen and all. That made the fault impossible to
                watch from the CPC side. This reproduces it over USB. */
            if (c == 'w') {
                static unsigned n;
                char line[64];
                snprintf(line, sizeof line, "This is line %u.", ++n);
                printf("speak: %s -> %d\n", line, ls4_speak_line(line));
            }
            if (c == 'a') audio_mix_probe();
            if (c == 'f') pf_arm(200000u);
            if (c == 'F') fdc_report();
            if (c == 'Y') rom_trace_dump();
            if (c == 'Z') rom_trace_arm();
            if (c == 'z') rom_trace_free();
            if (c == 'x') {
                hangrec_report();
                const int t = getchar_timeout_us(500000);
                if (t == '!' || t == '@') {
                    printf("hang recorder: hanging on purpose (%s)\n",
                           t == '!' ? "interrupts off -- the card should restart in 2 s"
                                    : "main loop, interrupts on -- press reset");
                    sleep_ms(100);
                    hangrec_test(t);
                }
            }

            /*  Change which ROM number a slot answers to, without touching
             *  its image.  N<slot><number>, 255 for silent.
             *
             *  Every background ROM the card serves claims firmware workspace
             *  when the CPC initialises it, and this machine carries four of
             *  them beside Parados. Workspace is the one resource a 464 has
             *  less of than the arithmetic suggests, and Parados keeps its
             *  variables at &BE4C upwards -- so being able to take ROMs out
             *  of the scan and put them back, reversibly and without erasing
             *  anybody's image, is how to find out whether that is the
             *  problem. ld_rom_set_number() was already there; it just had
             *  no way in from the console. */
            if (c == 'N') {
                const int slot = getchar_timeout_us(1000000);
                const int num  = getchar_timeout_us(1000000);
                if (slot < 0 || num < 0 || slot >= (int)ROM_SLOTS) {
                    puts("rom: N<slot><number> -- 255 means answer to nothing");
                } else {
                    ld_rom_set_number((unsigned)slot, (uint8_t)num);
                    printf("rom: slot %d now answers to %d%s\n", slot, num,
                           num == 255 ? " (silent)" : "");
#ifdef LS4_CPC_664_6128
                    if (num == 7)
                        puts("rom: kept, but this build never answers 7 -- the "
                             "664/6128's own AMSDOS does, ROMDIS or not");
#endif
                }
            }

            /*  Answer the disc controller's reads -- spelled out, because it
             *  is the one switch on this card that can put two devices on the
             *  data bus at once. With a DDI-1 fitted, &FB7E and &FB7F belong
             *  to it, and both cards would drive D0-D7 on the same cycle. */
            if (c == 'G') {
                const bool armed = (getchar_timeout_us(1000000) == 'O');
                if (!armed) {
                    puts("fdc: 'GO' to answer reads -- and take the real disc "
                         "interface out FIRST, or two cards drive the bus");
                } else {
                    fdc_reads(!fdc_reads_on());
                    if (fdc_reads_on()) rom_trace_init();
                    flashdisc_set_go(fdc_reads_on());   /* and remember it */
                    printf("fdc: answering reads %s at &%04X/&%04X\n",
                           fdc_reads_on() ? "ON -- &FAEE/&FBFE lent to the drive "
                                            "while the CPC uses it --" : "off",
                           (unsigned)FDC_MSR, (unsigned)FDC_DATA);
                }
            }

            /*  Which pair the controller answers: the Amstrad one, &FB7E --
             *  the DDI-1's, AMSDOS's, Parados's and the 464 VDOS 2.0's -- or
             *  the Vortex F1-S/D's, &FBF6, which VDOS 2.11 uses on a 664/6128
             *  beside the machine's own controller. Two letters, like GO. The
             *  664/6128 build is always Vortex: &FB7E is the machine's. */
#ifndef NO_ROM_EMU
            /*  QS: the fast ROM select on or off -- selects applied by PIO and
             *  DMA, about 0.15 us after the OUT, instead of by the bus
             *  interrupt (1-3 us and more). Off at boot while it is new; see
             *  rom_hw.c, "The fast select", and docs/futureos.md. */
            if (c == 'Q') {
                if (getchar_timeout_us(1000000) != 'S') {
                    puts("rom: 'QS' switches the fast ROM select on and off");
                } else {
                    ld_rom_fast_select(!ld_rom_fast_select_on());
                    flashdisc_set_romfast(ld_rom_fast_select_on());
                    printf("rom: selects applied by %s -- remembered\n",
                           ld_rom_fast_select_on() ? "PIO + DMA (fast)"
                                                   : "the bus interrupt");
                }
            }
#endif
            if (c == 'V') {
                if (getchar_timeout_us(1000000) != 'X') {
                    puts("fdc: 'VX' moves the controller between &FB7E/&FB7F "
                         "(Amstrad) and &FBF6/&FBF7 (Vortex)");
                } else {
                    fdc_set_vortex(!fdc_vortex());
                    flashdisc_set_vortex(fdc_vortex());  /* and remember it */
#ifdef LS4_CPC_664_6128
                    puts("fdc: this build is for the CPC 664/6128 -- the "
                         "controller stays at the Vortex pair");
#endif
                    printf("fdc: controller at &%04X/&%04X (%s)\n",
                           (unsigned)FDC_MSR, (unsigned)FDC_DATA,
                           fdc_vortex() ? "Vortex -- for VDOS" : "Amstrad");
                }
            }

            /*  A .dsk into PSRAM.  DSK<4-byte little-endian length><bytes>
             *
             *  Three letters before anything happens, for the reason 'ROM'
             *  needs them: everything after the header is read here, in the
             *  loop that also services the CPC bus, so one stray 'D' would
             *  start a transfer waiting for data nobody is sending.
             *
             *  Unlike 'ROM' this writes no flash -- PSRAM is memory -- so
             *  it parks no core. But "so it can be done with the CPC
             *  running" was wrong as first written, and audibly so: the
             *  194,816-byte loop sits INSIDE this console block, so for the
             *  several seconds it runs, the loop below it does not. No
             *  cpc_bus_poll, no audio refill, no greet_tick -- the bus
             *  unserviced and the announcement frozen mid-word.
             *
             *  So the transfer services them itself, once per byte. That is
             *  affordable by a wide margin: at 115200 baud a byte arrives
             *  every 87 us and cpc_bus_poll costs about 5, so this polls the
             *  bus MORE often during an upload than the main loop does
             *  normally.  */
            if (c == 'D') {
                const bool armed = (getchar_timeout_us(1000000) == 'S')
                                && (getchar_timeout_us(1000000) == 'K');
                uint32_t cap = 0, len = 0;
                uint8_t *buf = armed ? fdc_image_buffer(&cap) : 0;
                bool ok = armed && buf;
                if (!armed) {
                    puts("dsk: spell it -- DSK<4-byte LE length><bytes>");
                } else if (!buf) {
                    puts("dsk: no PSRAM -- nowhere to put an image");
                } else {
                    for (unsigned i = 0; i < 4u && ok; i++) {
                        const int v = getchar_timeout_us(1000000);
                        if (v < 0) ok = false;
                        else len |= (uint32_t)(v & 0xFF) << (8u * i);
                    }
                    if (ok && (!len || len > cap)) {
                        printf("dsk: length %u, capacity %u -- nothing "
                               "loaded\n", (unsigned)len, (unsigned)cap);
                        ok = false;
                    }
                }
                if (ok) {
                    printf("dsk: %u bytes -> psram\n", (unsigned)len);
                    for (uint32_t off = 0; off < len; off++) {
                        const int v = getchar_timeout_us(2000000);
                        if (v < 0) {
                            printf("dsk: the stream stopped at %u of %u -- "
                                   "the drive is empty\n",
                                   (unsigned)off, (unsigned)len);
                            ok = false;
                            break;
                        }
                        buf[off] = (uint8_t)v;
                        /*  The loop below is not running while we are in
                         *  here, so do its work. */
                        cpc_bus_poll();
                        greet_tick();
                        if (audio_mix_needs_fill()) audio_mix_fill();
                    }
                }
                if (ok) {
                    if (fdc_image_commit(len))
                        printf("dsk: loaded -- %s\n", fdc_image_status());
                    else
                        puts("dsk: dsk.c does not recognise those bytes -- "
                             "is it a CPCEMU or EXTENDED .dsk?");
                }
            }
            /*  The flash disc library, for tools/romloader.py and by hand:
             *
             *      LL                          list the slots and the drive
             *      LG<slot> / LW<slot>         load into / save from the drive
             *      LX<slot>                    erase a slot
             *      LS<slot><4-byte LE length><label length><label><bytes>
             *                                  a .dsk straight into a slot
             *      LR<slot>                    a disc back to the PC, as hex;
             *                                  LR 0 is the drive's working copy
             *
             *  Slots are raw bytes, 1-54; LW 0 means "back where it came from".
             *  Load, save and erase return at once and run from the main loop
             *  -- LL says how far they have got. */
            if (c == 'L') {
                static const char *res[] = { "ok", "busy", "empty slot",
                    "bad slot", "no disc in the drive", "the disc has no slot",
                    "damaged", "no room", "no library", "too big",
                    "ok -- writing the old disc back first" };
                const int sub = getchar_timeout_us(1000000);
                if (sub == 'L') {
                    flashdisc_list();
                } else if (sub == 'R') {
                    const int n = getchar_timeout_us(1000000);
                    const uint8_t r = n >= 0 ? flashdisc_download((unsigned)n) : 3;
                    if (r) printf("fd: R %d -> %s\n", n, r < 11 ? res[r] : "?");
                } else if (sub == 'G' || sub == 'W' || sub == 'X') {
                    const int n = getchar_timeout_us(1000000);
                    uint8_t r = 3;
                    if (n >= 0) r = sub == 'G' ? flashdisc_load((unsigned)n)
                                  : sub == 'W' ? flashdisc_save((unsigned)n)
                                               : flashdisc_erase((unsigned)n);
                    printf("fd: %c %d -> %s\n", sub, n, r < 11 ? res[r] : "?");
                } else if (sub == 'S') {
                    uint32_t cap = 0, len = 0;
                    char label[48];
                    const int n = getchar_timeout_us(1000000);
                    bool ok = n >= 1 && n <= (int)FD_SLOTS;
                    for (unsigned i = 0; i < 4u && ok; i++) {
                        const int v = getchar_timeout_us(1000000);
                        if (v < 0) ok = false;
                        else len |= (uint32_t)(v & 0xFF) << (8u * i);
                    }
                    int ll = ok ? getchar_timeout_us(1000000) : -1;
                    ok = ok && ll >= 0 && ll < (int)sizeof label;
                    for (int i = 0; ok && i < ll; i++) {
                        const int v = getchar_timeout_us(1000000);
                        if (v < 0) ok = false; else label[i] = (char)v;
                    }
                    if (ok) label[ll] = 0;
                    uint8_t *buf = ok ? flashdisc_stage(&cap) : 0;
                    if (!ok) {
                        puts("fd: spell it -- LS<slot><4-byte LE length><label length><label><bytes>");
                    } else if (!buf) {
                        puts("fd: busy, or no library -- nothing stored");
                    } else if (!len || len > cap) {
                        printf("fd: length %u, capacity %u -- nothing stored\n",
                               (unsigned)len, (unsigned)cap);
                    } else {
                        printf("fd: %u bytes -> stage, for slot %d\n", (unsigned)len, n);
                        for (uint32_t off = 0; off < len && ok; off++) {
                            const int v = getchar_timeout_us(2000000);
                            if (v < 0) {
                                printf("fd: the stream stopped at %u of %u -- nothing "
                                       "stored\n", (unsigned)off, (unsigned)len);
                                ok = false;
                                break;
                            }
                            buf[off] = (uint8_t)v;
                            cpc_bus_poll();         /* as the DSK upload does */
                            greet_tick();
                            if (audio_mix_needs_fill()) audio_mix_fill();
                        }
                        if (ok) {
                            const uint8_t r = flashdisc_store((unsigned)n, len, label);
                            printf("fd: store in slot %d -> %s\n", n, r < 10 ? res[r] : "?");
                        }
                    }
                } else {
                    puts("fd: LL | LG<n> | LW<n> | LX<n> | LR<n> | LS<n><len><label>...");
                }
            }
            /*  The Emu modes take SBY from DECtalk, so an `h` typed during
                the boot announcement read 3f -- speaking -- where it wanted
                the idle byte, and failed both (2026-11-05). The card was
                right: it was speaking. */
            if (c == 'h') {
                if (greet_busy())
                    puts("h: the boot greeting is still playing, and this test "
                         "needs a quiet card -- h again in a moment");
                else
                    cpc_bus_ald_test();
            }
            if (c == 'k') drum_kit_build();
            if (c == 't') drum_kit_play(0);
            if (c == 'y') drum_kit_play(1);
            if (c == 'u') drum_kit_timecheck();
            if (c == 'o') {   /* cycle the SP0256 release tail */
                /* 0xFFFF is the part's own behaviour: it sustains
                   until the next allophone, measured on real
                   silicon. The others bound it, for a card whose
                   mixer is shared with three other sources. */
                static const unsigned step[] = { 0xFFFFu, 0, 150, 300, 900 };
                static unsigned at = 2u;   /* where the boot default sits, so
                                              one press steps off it and the
                                              cycle can come back to it */
                at = (at + 1u) % (sizeof step / sizeof step[0]);
                sp0256_speak_set_hold_ms(step[at]);
                if (step[at] == 0xFFFFu)
                    puts("sp0256 sustain: until the next allophone"
                         "  (what the real chip does)");
                else
                    printf("sp0256 sustain: %u ms%s\n", step[at],
                           step[at] ? "" : "  (silence at the halt)");
            }
            /*  The allophone timing in the &ED/&EC emulation modes. Three
                modes existed and nothing ever called the setter, so it sat on
                its default and the choice was unreachable from the CPC and
                from here alike. It wants ears, not analysis -- which is
                exactly why it needs to be on the console. */
            if (c == 'l') {
                ls4_line_trace = !ls4_line_trace;
                printf("line trace: %s\n", ls4_line_trace ? "on" : "off");
            }
            if (c == 'v') {
                static const char *nm[] = {
                    "NONE   -- DECtalk chooses every duration",
                    "PAUSES -- keep the stream's pauses, free the rest",
                    "FULL   -- every allophone held to its native length"
                };
                static int at = 2;              /* FULL is the default */
                at = (at + 1) % 3;
                ls4_proto_set_allo_timing((ls4_allo_timing_t)at);
                printf("allophone timing: %s\n", nm[at]);
            }
            if (c == 'K') drum_kit_receive();
            if (c >= '0' && c <= '9') drum_kit_hit((unsigned)(c - '0'));
            if (c == 'c') { cpc_bus_trace_clear(); puts("trace re-armed"); }
            /* 's' proves the serial path with nothing plugged in: funcsel 11
               or it was never going to send a byte. 'S' then makes the MP3
               module reset and play track 1, so the whole path can be heard
               without the CPC. */
            if (c == 's') ls4_serial_report();
            if (c == 'S') {
                ls4_serial_mp3_cmd(0x0C, 0, 0);          /* reset        */
                sleep_ms(1500);
                ls4_serial_mp3_cmd(0x06, 0, 25);         /* volume       */
                ls4_serial_mp3_cmd(0x0F, 1, 1);          /* 01/001.mp3   */
                puts("mp3: if the module and a card are fitted, that plays.");
            }
            /*  A transport, because 'S' resets and plays and so cannot stop
                anything -- and the module keeps playing on its own once told
                to, whatever this card does afterwards. YX5300: 0x16 stop,
                0x0E pause, 0x0D resume, 0x01/0x02 previous and next. */
            if (c == 'X') ls4_serial_mp3_cmd(0x16, 0, 0);
            if (c == 'P') ls4_serial_mp3_cmd(0x0E, 0, 0);
            if (c == 'p') ls4_serial_mp3_cmd(0x0D, 0, 0);
            if (c == '>') ls4_serial_mp3_cmd(0x01, 0, 0);
            if (c == '<') ls4_serial_mp3_cmd(0x02, 0, 0);
            /* Reboot into BOOTSEL so a new build can be flashed without
               reaching behind the CPC to power-cycle the card. Spelled out
               for the same reason as 'ROM' below: one stray byte on this
               port should not take the card off the bus. */
            if (c == 'B') {
                if (getchar_timeout_us(1000000) == 'L') {
                    puts("bootsel: see you in a moment");
                    sleep_ms(50);          /* let the message reach the host */
                    rom_reset_usb_boot(0, 0);
                } else {
                    puts("bootsel: spell it -- BL");
                }
            }
#ifndef NO_ROM_EMU
            if (c == 'n') {
                for (unsigned i = 0; i < ROM_SLOTS; i++) {
                    const uint8_t n = ld_rom_number(i);
                    const uint8_t *img = ld_rom_image(i);
                    printf("  slot %u: ", i);
                    if (n == ROM_NUM_NONE) printf("no ROM number -- silent");
                    else                   printf("answers to ROM %u", n);
                    if (rom_trace_borrows(i)) {
                        puts("   SRAM lent to the execution trace (flash copy intact)");
                        continue;
                    }
                    /* A CPC ROM header: type, then the name-table address.
                       Type 1 is a background ROM, which is what an RSX is. */
                    printf("   header %02x %02x %02x %02x  name table %04x",
                           img[0], img[1], img[2], img[3],
                           (unsigned)(img[4] | (img[5] << 8)));
                    /*  Two checksums over the stored image, so "is what the
                        card holds the file we meant to put there" is one
                        keypress rather than an afternoon.
                     *
                     *  LS3.ROM's own init does the second one -- it sums all
                     *  16 KB and requires the total less the last byte to
                     *  equal the last byte -- and it is the only ROM we run
                     *  that checks itself, which makes it the one that finds
                     *  a bad byte. If `self` says BAD here, the image in
                     *  flash is wrong and nothing about the bus is implicated;
                     *  if it says ok and the CPC still reports a checksum
                     *  error, the image is right and the reads are not.
                     *
                     *  sum32 is for comparing against a file on the host:
                     *    python3 -c "d=open('X.ROM','rb').read();
                     *               print(hex(sum(d)&0xFFFFFFFF))"
                     */
                    {
                        uint32_t sum32 = 0;
                        uint8_t  sum8  = 0;
                        for (unsigned k = 0; k < ROM_SIZE; k++) {
                            sum32 += img[k];
                            sum8  = (uint8_t)(sum8 + img[k]);
                        }
                        const uint8_t last = img[ROM_SIZE - 1u];
                        /*  "no" is not a fault. Only LS3.ROM carries the
                            byte that makes this arithmetic work; VHLSAI.ROM
                            and DKSPEECH.ROM never self-check and read "no"
                            when they are perfectly intact. It matters only
                            for an image that is supposed to pass. */
                        printf("  sum32 %08x  ls3-selfsum %s\n", (unsigned)sum32,
                               (uint8_t)(sum8 - last) == last ? "ok" : "no");
                    }
                }
                printf("  active slot: %d\n", ld_rom_active_slot());
                rom_hw_debug();
                {
                    unsigned calls, hits, rn, rat; const uint8_t *r;
                    ld_rom_select_stats(&calls, &hits, &r, &rn, &rat);
                    printf("  ROM selects seen: %u, of which ours: %u\n",
                           calls, hits);
                    printf("  main loop: %.2f us a pass\n", (double)loop_us);
                    printf("  last numbers asked for:");
                    for (unsigned i = 0; i < rn; i++)
                        printf(" %u", r[(rat + i) % rn]);
                    puts("");
                }
                /*  The drum sample table shares the flash below the ROM
                    images with them, and lost a sector to the flash disc
                    settings until 2026-11-05: say whether it is there. */
                printf("  drum sample table: %d entries\n", ld_table_count());
            }
            /* Load a ROM over USB: "ROM", then a slot byte, a ROM-number
               byte, and 16384 bytes of image. Keeping images out of the
               firmware binary is deliberate -- the ROMs people run on this
               card are not ours to ship, so they arrive at run time and live
               in their own flash region.
             
               It spells the word out because it is destructive and because
               everything after it is read HERE, in the main loop, which also
               services the CPC bus and refills the audio buffers. One stray
               'R' on this port would otherwise start a transfer that waits
               for data nobody is sending. Two more characters make that
               vanishingly unlikely, and a one-second timeout keeps a wrong
               guess cheap. */
            if (c == 'M') psram_probe();

            /*  PlayCity without the CPC.
             *
             *  It drives the same playcity_bus_write() the bus drain calls,
             *  so it exercises the port decode, both chips and the mixer --
             *  everything except getting the write off the bus. That split
             *  is the whole value of it: the first card-side test was silent
             *  because the watcher's ISR dropped &F8xx before the drain ran,
             *  and at that point nothing in the audio half had ever made a
             *  sound either, so one silence meant two possible faults.
             *
             *  The chord sustains by itself -- the chips hold what they were
             *  told -- so this needs no delay loop and does not hold up the
             *  bus. Press C again to silence it. */
            if (c == 'C') {
                /*  The greeting's own ready flourish, on its own: the sung
                 *  melody doubled on the chips, with chords and a bass.
                 *  It drives playcity_bus_write(), the same entry the bus
                 *  drain uses, so it exercises the decode, both chips and
                 *  the mixer -- everything except getting a write off the
                 *  CPC's bus, which is the half that was broken when
                 *  PlayCity first went silent. */
                greet_playcity();
                puts("playcity: the ready sequence, in chords");
            }

            /*  The OPL3 without the CPC, through opl_bus_write() like the bus. */
            if (c == 'O') {
                const int p = getchar_timeout_us(1000000);
                const int k = p == 'P' ? getchar_timeout_us(1000000) : -1;
                switch (k) {
                case 'T': opl_demo_start(time_us_32()); puts("opl3: the Canon"); break;
                case 'X': opl_demo_stop(time_us_32());
                          opl_bus_reset(time_us_32()); puts("opl3: off");      break;
                case 'L': opl_demo_load(time_us_32());
                          puts("opl3: all 36 operators, held -- 'OPX' stops"); break;
                case '0': case '1':
                          opl_dev_enable(k == '1');
                          printf("opl3: &FFC4-&FFC7 %s\n", k == '1' ? "taken" : "ignored"); break;
                case 'S': {
                    static uint32_t since;
                    const uint32_t now = time_us_32(), span = now - since;
                    opl_stats_t s;
                    opl_dev_stats(&s);
                    since = now;
                    printf("opl3: %s, %s\n", s.enabled ? "listening" : "ignored",
                           s.running ? "sounding" : "silent");
                    printf("  %u writes, %u lost   %u blocks made, %u left out   %u samples dry   peak %d\n",
                           (unsigned)s.writes, (unsigned)s.lost, (unsigned)s.blocks,
                           (unsigned)s.skipped, (unsigned)s.dry, (int)s.peak);
                    printf("  core 1: %.1f %% of %.2f s, longest visit %u us, furthest behind %u us\n",
                           span ? 100.0 * s.busy_us / span : 0.0, span / 1e6,
                           (unsigned)s.busy_max_us, (unsigned)s.late_max_us);
                    break;
                }
                default: puts("opl3: OPT play  OPX stop  OPS statistics  OP0/OP1 off/on  OPL full load");
                }
            }

            if (c == 'R') {
                static uint8_t page[4096];
                bool armed = (getchar_timeout_us(1000000) == 'O')
                          && (getchar_timeout_us(1000000) == 'M');
                const int slot = armed ? getchar_timeout_us(1000000) : -1;
                const int num  = armed ? getchar_timeout_us(1000000) : -1;
                if (!armed) {
                    puts("rom: spell it -- ROM<slot><number><16384 bytes>");
                } else if (slot < 0 || num < 0 || slot >= (int)ROM_SLOTS) {
                    puts("rom: bad header, nothing written");
                } else {
                    bool ok = true;
                    /*  The announcement is still playing if this came in
                        straight after a reflash, and ld_rom_write() parks the
                        core DECtalk runs on. Stop it cleanly rather than
                        chop it up. */
                    if (greet_busy()) {
                        greet_abort();
                        puts("rom: greeting cut short for the flash write");
                    }
                    printf("rom: 16384 bytes -> slot %d, as ROM %d\n", slot, num);
                    for (unsigned off = 0; off < 16384u && ok; off += sizeof page) {
                        for (unsigned i = 0; i < sizeof page; i++) {
                            const int v = getchar_timeout_us(2000000);
                            if (v < 0) { ok = false; break; }
                            page[i] = (uint8_t)v;
                        }
                        if (ok) {
                            ld_rom_write((unsigned)slot, off, page, sizeof page);
                            printf("  %u/16384\n", off + (unsigned)sizeof page);
                        }
                    }
                    if (!ok) puts("rom: timed out; slot is partly written");
                    else {
                        ld_rom_set_number((unsigned)slot, (uint8_t)num);
                        puts("rom: stored and selected");
                    }
                }
            }
#endif
            if (c == 'T') {
                /* 'T', not 't' -- 't' plays a drum beat, and both were bound
                   to it, so a single keypress did both. The clock was the
                   undocumented one of the pair, so it moved. */
                /* Reads the clock the same way the &DD-&D1 commands do, so
                   what this prints is exactly what the card would say. */
                ls4_time_t tm;
                if (!ls4_rtc_get(&tm)) {
                    puts("clock: not answering, or never set");
                } else {
                    printf("clock: %u 20%02u-%02u-%02u %02u:%02u:%02u  %d C\n",
                           tm.weekday, tm.year, tm.month, tm.date,
                           tm.hour, tm.min, tm.sec, (int)tm.temp_c);
                }
            }
        }
        PF_STAGE(PF_CONSOLE);
        cpc_bus_poll();
        fdc_tick();             /* the disc controller's status and data */
        flashdisc_tick();       /* saves and loads, a sector at a time */
        PF_STAGE(PF_BUS);
        ls4_serial_poll();      /* MIDI and MP3 bytes out, without blocking */
        cpc_bus_act_tick();     /* D4/D5 on GP45: blips on any matched cycle */
        greet_tick();           /* the boot announcement, a slice at a time */
        opl_demo_tick(time_us_32());    /* 'OPT', a no-op otherwise */
        drum_kit_tick();        /* and the stage-5 drum patterns, likewise */
        PF_STAGE(PF_TICKS);

        /*  Flash writes wait for the bus to go quiet.
         *
         *  An erase parks both cores and turns interrupts off for tens of
         *  milliseconds, and the upper-ROM select is handled in cpc_bus's
         *  write interrupt -- so erasing while the CPC is inside one of our
         *  RSXs returns it into a ROM that is not being served. That is what
         *  crashed GHOST.BAS partway through its second |PCMUP. Uploads now
         *  stage in SRAM and land here instead.
         *
         *  250 ms, because the CPC's own interrupt period is 3.3 ms and an
         *  RSX that is between bytes is never quiet for anywhere near this
         *  long -- |PCMUP's transfer loop writes every 7 us and even the
         *  paced path every 0.8 ms. */
        /*  ... and not while the card is speaking, and one sector at a
         *  time with a gap between.
         *
         *  An erase parks core 1, which is where DECtalk runs. |PCMERASE
         *  says "Erasing the sample store" and then erased 32 sectors
         *  immediately, so the sentence came out stuttered with the audio
         *  ring replaying underneath it. Waiting for the speech to finish
         *  fixes that; spacing the sectors 40 ms apart -- the ring holds
         *  93 ms -- keeps the mixer fed through the rest. */
        {
            const uint32_t t = to_ms_since_boot(get_absolute_time());
            static uint32_t commit_at;
            const int work = ld_store_commit_pending() || ld_rom_commit_pending();
            if (work && cpc_bus_idle_ms() >= 250u
                && ls4_speak_idle() && !greet_busy()
                && (uint32_t)(t - commit_at) >= 40u) {
                commit_at = t;
                if (ld_store_commit_pending()) {
                    ld_store_commit();
                    if (!ld_store_commit_pending()) puts("drum: store written");
                } else {
                    ld_rom_commit();
                    if (!ld_rom_commit_pending()) puts("rom: slot written");
                }
            }
        }
#ifndef NO_ROM_EMU
        rom_hw_poll();          /* no-op unless the bring-up responder is in */
#endif
        PF_STAGE(PF_COMMIT);
        /* Drives the &ED / &EC flush timer: an allophone stream is spoken
           once the CPC stops writing to it. */
        {
            uint32_t now = to_ms_since_boot(get_absolute_time());
            static uint32_t led_at;
            ls4_proto_tick(now);
            ls4_rtc_tick(now);      /* the clock, a bus step a pass */
            /* Decays the meter at about 30 Hz, which is what makes it read
               as a bar falling back rather than latching at the loudest
               thing that ever happened. */
            if ((uint32_t)(now - led_at) >= 33u) { led_at = now; ls4_leds_tick(); }
        }
        PF_STAGE(PF_PROTO);
        audio_mix_direct(ls4_proto_wants_direct_audio());
        if (audio_mix_needs_fill()) audio_mix_fill();
        PF_STAGE(PF_AUDIO);
        pf_pass_end();
    }
}
