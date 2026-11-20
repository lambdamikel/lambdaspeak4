/* The hang recorder. LambdaSpeak 4, GPL-3.
 *
 *  Why it exists: on 2026-11-19 and -20 the card hung outright on the 6128
 *  -- the console took one byte over USB and then no more -- and a hung card
 *  says nothing about itself. USB is serviced from a low-priority interrupt
 *  (stdio_usb's worker), so a dead console means something above it never
 *  lets go: an interrupt handler that spins, a loop with interrupts off, or a
 *  fault, whose default handler is a breakpoint that locks the core.
 *
 *  So: a heartbeat at the LOWEST priority, every 10 ms, and a sampler on the
 *  NMI, every 100 ms, which nothing can mask. When the heartbeat has not
 *  moved for 2 s, the NMI writes down what it interrupted -- the stacked PC
 *  and LR, which exception was running (IPSR), PRIMASK, the active and
 *  pending interrupts, 32 words of the stack for a backtrace -- into RAM the
 *  C runtime does not clear, and restarts the card by the watchdog. A fault
 *  writes its own registers first and then waits for the NMI. Console 'x'
 *  prints the record; it survives restarts until the next hang overwrites it.
 *
 *  2 s is far above anything legitimate: flash writes mask interrupts one
 *  sector at a time (flashdisc.c, rom_hw.c, drum_store.c), tens of ms each.
 *  The main-loop rule (3 s, CPC on) counts cpc_bus_poll() as progress, which
 *  the uploads and dumps call, and every flash-sector write bumps
 *  hangrec_main_hb itself -- drum_store's flush_stage() burns up to 16 in a
 *  row from inside a CPC's sample write, ~1 s, more on a tired flash part.
 *
 *  Everything here that the NMI or a fault reaches is in SRAM: either can
 *  land in the middle of a flash erase, with XIP off.  */
#include <stddef.h>
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/irq.h"
#include "hardware/structs/timer.h"
#include "hardware/structs/watchdog.h"
#include "hardware/structs/psm.h"
#include "hardware/structs/m33_eppb.h"
#include "hangrec.h"
#include "cpc_bus.h"

#define HR_MAGIC     0x48414e47u          /* "HANG" */
#define HB_US        10000u               /* heartbeat period */
#define NMI_US       100000u              /* sampler period */
#define STALL_TICKS  20u                  /* 2 s of samples with no heartbeat */
#define MAIN_TICKS   30u                  /* 3 s with no main-loop progress... */
#define CPC_ON_MS    1000u                /* ...while the CPC is on the bus */
#define HR_STACK_N   32u

typedef struct {
    uint32_t magic, seq;
    uint32_t why;                         /* 1 interrupts stalled, 2 main loop */
    uint32_t uptime_ms;                   /* when it was written */
    /* what the NMI interrupted */
    uint32_t pc, lr, xpsr, sp, exc_return, primask;
    uint32_t icsr, iabr[2], ispr[2];
    uint32_t main_hb_age_ms;              /* since the main loop last went round */
    uint32_t stack[HR_STACK_N];
    /* a fault, if one came first */
    uint32_t faulted, f_pc, f_lr, f_xpsr, cfsr, hfsr, mmfar, bfar, sfsr, sfar;
    uint32_t sum;                         /* of everything above */
} hangrec_t;

static hangrec_t __uninitialized_ram(hr);
static hangrec_t hr_boot;                 /* the record found at boot */
static bool      hr_boot_ok;

/*  The SNAPSHOT: written on every NMI, so whatever stops the card -- even a
 *  main loop spinning with interrupts on, which never stops the heartbeat --
 *  the last 1.6 s before the restart are there afterwards, if RAM survives
 *  the restart (a watchdog one does; the reset button is what 'x@' tests).
 *  pc[]/psr[] are what each NMI interrupted: IPSR 0 is the main loop. */
#define SNAP_N 16u
typedef struct {
    uint32_t magic, boot, nmis, uptime_ms;
    uint32_t hb_age_ms, main_age_ms;      /* since each heartbeat last moved */
    uint32_t n, pc[SNAP_N], psr[SNAP_N], lr[SNAP_N];
    uint32_t sum;
} hrsnap_t;
#define SNAP_MAGIC 0x534e4150u            /* "SNAP" */
static hrsnap_t __uninitialized_ram(snap);
static hrsnap_t snap_boot;
static bool     snap_boot_ok;
static volatile uint32_t nmis, hb_seen_ms, main_stuck, isr_seen, isr_seen_ms;

volatile uint32_t hangrec_main_hb;        /* the main loop's own count */
static volatile uint32_t hb, hb_seen, stuck, main_seen, main_seen_ms;
static volatile uint32_t f_pend[10];      /* a fault's registers, until the NMI */
static volatile uint32_t f_have;

#define REG(a) (*(volatile uint32_t *)(uintptr_t)(a))

static uint32_t __not_in_flash_func(hr_sum)(const hangrec_t *r)
{
    const uint32_t *w = (const uint32_t *)r;
    uint32_t s = 0x1234567u;
    for (unsigned i = 0; i < offsetof(hangrec_t, sum) / 4u; i++)
        s = (s ^ w[i]) * 16777619u;
    return s;
}

static uint32_t __not_in_flash_func(snap_sum)(const hrsnap_t *r)
{
    const uint32_t *w = (const uint32_t *)r;
    uint32_t s = 0x7654321u;
    for (unsigned i = 0; i < offsetof(hrsnap_t, sum) / 4u; i++)
        s = (s ^ w[i]) * 16777619u;
    return s;
}

static void __isr __not_in_flash_func(hb_isr)(void)
{
    timer1_hw->intr = 1u << 1;
    timer1_hw->alarm[1] = timer1_hw->timerawl + HB_US;
    hb++;
}

static void __not_in_flash_func(hr_reboot)(void)
{
    hw_clear_bits(&watchdog_hw->ctrl, WATCHDOG_CTRL_ENABLE_BITS);
    hw_set_bits(&psm_hw->wdsel, PSM_WDSEL_BITS &
                ~(PSM_WDSEL_ROSC_BITS | PSM_WDSEL_XOSC_BITS));
    watchdog_hw->scratch[4] = 0;          /* an ordinary boot */
    hw_set_bits(&watchdog_hw->ctrl, WATCHDOG_CTRL_TRIGGER_BITS);
    for (;;) __asm volatile ("nop");
}

void __used __not_in_flash_func(hangrec_nmi_c)(uint32_t *frame, uint32_t exc_return)
{
    timer1_hw->intr = 1u << 0;
    timer1_hw->alarm[0] = timer1_hw->timerawl + NMI_US;

    const uint32_t now_ms = timer_hw->timerawl / 1000u;
    nmis++;
    const uint32_t prog = hangrec_main_hb + cpc_bus_polls;
    if (prog != main_seen) { main_seen = prog; main_seen_ms = now_ms; main_stuck = 0; }
    else main_stuck++;
    if (cpc_bus_isr_runs != isr_seen) { isr_seen = cpc_bus_isr_runs; isr_seen_ms = now_ms; }
    {
        hrsnap_t *q = &snap;
        const uint32_t i = q->n % SNAP_N;
        q->pc[i] = frame[6]; q->psr[i] = frame[7]; q->lr[i] = frame[5];
        q->n++;
        q->nmis = nmis;
        q->uptime_ms = now_ms;
        q->main_age_ms = now_ms - main_seen_ms;
        q->hb_age_ms = (hb != hb_seen) ? 0u : now_ms - hb_seen_ms;
        q->sum = snap_sum(q);
    }
    uint32_t why = 0;
    if (hb != hb_seen) { hb_seen = hb; hb_seen_ms = now_ms; stuck = 0; }
    else if (++stuck >= STALL_TICKS) why = 1;
    if (!why && main_stuck >= MAIN_TICKS && now_ms - isr_seen_ms < CPC_ON_MS) why = 2;
    if (!why) return;

    hangrec_t *r = &hr;
    const uint32_t seq = (r->magic == HR_MAGIC && r->sum == hr_sum(r)) ? r->seq + 1u : 1u;
    for (unsigned i = 0; i < sizeof *r / 4u; i++) ((volatile uint32_t *)r)[i] = 0;
    r->magic = HR_MAGIC;
    r->seq = seq;
    r->why = why;
    r->uptime_ms = now_ms;
    r->pc = frame[6]; r->lr = frame[5]; r->xpsr = frame[7];
    r->sp = (uint32_t)(uintptr_t)frame; r->exc_return = exc_return;
    uint32_t pm;
    __asm volatile ("mrs %0, primask" : "=r"(pm));
    r->primask = pm;
    r->icsr = REG(0xE000ED04u);
    r->iabr[0] = REG(0xE000E300u); r->iabr[1] = REG(0xE000E304u);
    r->ispr[0] = REG(0xE000E200u); r->ispr[1] = REG(0xE000E204u);
    r->main_hb_age_ms = now_ms - main_seen_ms;
    /* the words above the frame: the interrupted code's own stack, where
       its callers' return addresses are. 8 words of basic frame first. */
    for (unsigned i = 0; i < HR_STACK_N; i++) {
        const uint32_t a = (uint32_t)(uintptr_t)(frame + 8 + i);
        r->stack[i] = (a >= 0x20000000u && a < 0x20082000u) ? frame[8 + i] : 0u;
    }
    if (f_have) {
        r->faulted = 1;
        r->f_pc = f_pend[0]; r->f_lr = f_pend[1]; r->f_xpsr = f_pend[2];
        r->cfsr = f_pend[3]; r->hfsr = f_pend[4]; r->mmfar = f_pend[5];
        r->bfar = f_pend[6]; r->sfsr = f_pend[7]; r->sfar = f_pend[8];
    }
    r->sum = hr_sum(r);
    hr_reboot();
}

void __used __not_in_flash_func(hangrec_fault_c)(uint32_t *frame)
{
    f_pend[0] = frame[6]; f_pend[1] = frame[5]; f_pend[2] = frame[7];
    f_pend[3] = REG(0xE000ED28u); f_pend[4] = REG(0xE000ED2Cu);
    f_pend[5] = REG(0xE000ED34u); f_pend[6] = REG(0xE000ED38u);
    f_pend[7] = REG(0xE000EDE4u); f_pend[8] = REG(0xE000EDE8u);
    f_have = 1;
    for (;;) __asm volatile ("nop");      /* the NMI takes it from here */
}

/*  The vectors. Naked, so the frame pointer is the one the exception made:
 *  bit 2 of EXC_RETURN says which stack it went on. */
void __attribute__((naked, section(".time_critical.hangrec_nmi"))) isr_nmi(void)
{
    __asm volatile (
        "tst lr, #4      \n"
        "ite eq          \n"
        "mrseq r0, msp   \n"
        "mrsne r0, psp   \n"
        "mov r1, lr      \n"
        "push {r4, lr}   \n"
        "bl hangrec_nmi_c\n"
        "pop {r4, pc}    \n");
}

void __attribute__((naked, section(".time_critical.hangrec_fault"))) isr_hardfault(void)
{
    __asm volatile (
        "tst lr, #4       \n"
        "ite eq           \n"
        "mrseq r0, msp    \n"
        "mrsne r0, psp    \n"
        "b hangrec_fault_c\n");
}

void hangrec_init(void)
{
    if (hr.magic == HR_MAGIC && hr.sum == hr_sum(&hr)) {
        hr_boot = hr;
        hr_boot_ok = true;
    }
    if (snap.magic == SNAP_MAGIC && snap.sum == snap_sum(&snap)) {
        snap_boot = snap;
        snap_boot_ok = true;
    }
    {
        const uint32_t boot = snap_boot_ok ? snap_boot.boot + 1u : 1u;
        for (unsigned i = 0; i < sizeof snap / 4u; i++) ((volatile uint32_t *)&snap)[i] = 0;
        snap.magic = SNAP_MAGIC;
        snap.boot = boot;
        snap.sum = snap_sum(&snap);
    }
    /* heartbeat: alarm 1, the lowest priority there is */
    irq_set_exclusive_handler(TIMER1_IRQ_1, hb_isr);
    irq_set_priority(TIMER1_IRQ_1, PICO_LOWEST_IRQ_PRIORITY);
    hw_set_bits(&timer1_hw->inte, 1u << 1);
    timer1_hw->alarm[1] = timer1_hw->timerawl + HB_US;
    irq_set_enabled(TIMER1_IRQ_1, true);
    /* sampler: alarm 0, routed to this core's NMI and not to the NVIC */
    hw_set_bits(&timer1_hw->inte, 1u << 0);
    timer1_hw->alarm[0] = timer1_hw->timerawl + NMI_US;
    eppb_hw->nmi_mask[0] |= 1u << TIMER1_IRQ_0;
}

/*  The recorder's own test, from the console, CPC off: '!' spins with
 *  interrupts off (the NMI must restart the card in 2 s), '@' spins in the
 *  main loop with them on (only the reset button ends it). */
void __not_in_flash_func(hangrec_test)(int kind)
{
    if (kind == '!') {
        __asm volatile ("cpsid i");
        for (;;) __asm volatile ("nop");
    }
    if (kind == '@')
        for (;;) __asm volatile ("nop");
}

void hangrec_report(void)
{
    printf("-- hang recorder -- boot %u: heartbeat %u, main loop %u, NMI samples %u\n",
           (unsigned)snap.boot, (unsigned)hb, (unsigned)hangrec_main_hb, (unsigned)nmis);
    if (snap_boot_ok) {
        const hrsnap_t *q = &snap_boot;
        printf("before this boot (boot %u): %u NMI samples, last at %u ms; "
               "heartbeat still for %u ms, main loop still for %u ms\n",
               (unsigned)q->boot, (unsigned)q->nmis, (unsigned)q->uptime_ms,
               (unsigned)q->hb_age_ms, (unsigned)q->main_age_ms);
        const unsigned k = q->n < SNAP_N ? (unsigned)q->n : SNAP_N;
        for (unsigned j = 0; j < k; j++) {
            const unsigned i = (unsigned)((q->n - k + j) % SNAP_N);
            const unsigned ip = q->psr[i] & 0x1FFu;
            if (ip == 0)
                printf("  pc %08x  lr %08x  main loop\n", (unsigned)q->pc[i], (unsigned)q->lr[i]);
            else
                printf("  pc %08x  lr %08x  %s %u\n", (unsigned)q->pc[i], (unsigned)q->lr[i],
                       ip >= 16 ? "IRQ" : "exception", ip >= 16 ? ip - 16u : ip);
        }
    } else {
        puts("no snapshot from before this boot (power-on, or RAM did not survive)");
    }
    if (!hr_boot_ok) { puts("no stall recorded since power-on"); return; }
    const hangrec_t *r = &hr_boot;
    static const char *const exc[] = { "thread (main loop)", "reset", "NMI",
        "HardFault", "MemManage", "BusFault", "UsageFault", "SecureFault" };
    const unsigned ipsr = r->xpsr & 0x1FFu;
    printf("hang #%u (%s), %u ms after that boot; the main loop had not gone "
           "round for %u ms\n", (unsigned)r->seq,
           r->why == 2 ? "main loop stuck, CPC on" : "interrupts stuck",
           (unsigned)r->uptime_ms, (unsigned)r->main_hb_age_ms);
    if (ipsr < 8u) printf("running: %s", exc[ipsr]);
    else if (ipsr >= 16u) printf("running: IRQ %u", ipsr - 16u);
    else printf("running: exception %u", ipsr);
    printf("   PRIMASK %u   pc %08x  lr %08x  xpsr %08x  sp %08x  exc_return %08x\n",
           (unsigned)r->primask, (unsigned)r->pc, (unsigned)r->lr,
           (unsigned)r->xpsr, (unsigned)r->sp, (unsigned)r->exc_return);
    printf("icsr %08x  active irqs %08x %08x  pending %08x %08x\n",
           (unsigned)r->icsr, (unsigned)r->iabr[0], (unsigned)r->iabr[1],
           (unsigned)r->ispr[0], (unsigned)r->ispr[1]);
    if (r->faulted)
        printf("FAULT first: pc %08x  lr %08x  xpsr %08x  cfsr %08x  hfsr %08x  "
               "mmfar %08x  bfar %08x  sfsr %08x  sfar %08x\n",
               (unsigned)r->f_pc, (unsigned)r->f_lr, (unsigned)r->f_xpsr,
               (unsigned)r->cfsr, (unsigned)r->hfsr, (unsigned)r->mmfar,
               (unsigned)r->bfar, (unsigned)r->sfsr, (unsigned)r->sfar);
    printf("stack above the frame:");
    for (unsigned i = 0; i < HR_STACK_N; i++)
        printf("%s%08x", (i % 8u) ? " " : "\n  ", (unsigned)r->stack[i]);
    printf("\n");
}
