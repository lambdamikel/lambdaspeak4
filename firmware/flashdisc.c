/*  Flash discs: a library of disc images in the card's flash.  GPL-3.
 *
 *  THE PICTURE. The drive's disc is a working copy in PSRAM: fast, written in
 *  place by every SAVE, and it survives a reflash or a card reset -- but not a
 *  power cut. Flash holds up to 54 discs and survives everything. A disc is
 *  copied in when it is loaded and copied back when it is saved; in between,
 *  PSRAM is the truth.
 *
 *  THE MAP, from the top of the 16 MB flash down. The top four belong to
 *  rom_hw.c and drum_store.c and these definitions must agree with theirs:
 *
 *      LambdaDrum sample store         128 KB
 *      ROM images, 8 x 16 KB           128 KB
 *      ROM slot-to-number map          one sector
 *      LambdaDrum sample table         one sector    (FD_TOP)
 *      54 disc slots x 256 KB          13.5 MB       (FD_BASE up)
 *      this library's settings         one sector    (FD_CFG)
 *
 *  which puts slot 1 at 2.24 MB, with the firmware (0.9 MB) below the
 *  settings and room to double. flashdisc_init() checks that the firmware
 *  really does end below FD_CFG and refuses to run if it ever does not.
 *
 *  The settings sat ABOVE the slots until 2026-11-05, in the sector this map
 *  said was theirs -- and drum_store.c's said was the sample table's. Both
 *  worked out to 0xFBE000, and each write erases the whole 4 KB, so loading
 *  a flash disc (which records the active slot) wiped the drum table, and
 *  uploading a kit wiped GO and the active slot. Found by a documentation
 *  audit, not by a symptom: SEQ.BAS plays by page number and never asks the
 *  table. Moving the settings below the slots leaves every stored disc
 *  exactly where it was.
 *
 *  A SLOT is a header sector -- magic, length, sum, label -- then the image.
 *  A standard 178K disc is a 190 KB .dsk and fits one slot; anything bigger
 *  runs on into the following slots, whose own "header" sectors are then just
 *  that disc's data. owners() is what knows which is which.
 *
 *  SAVING writes only the 4 KB sectors that differ, so saving a disc after
 *  one small file is one or two erases rather than forty-eight. The header
 *  goes last, and its sum is taken from the flash AS WRITTEN, so a slot whose
 *  header is valid is a slot whose bytes are -- a save cut off half way
 *  leaves the old header, which then no longer matches, and the slot reads
 *  as damaged rather than silently wrong.
 *
 *  AND THE BUS KEEPS RUNNING THROUGH IT. An erase takes about 45 ms with XIP
 *  off. The ROM and drum commits disable every interrupt for that and so have
 *  to wait for the CPC to look idle -- which it does not, for 45 ms, if it is
 *  running AMSDOS out of this card. But everything the bus watcher's
 *  interrupt reaches has been in SRAM since 2026-11-03, code and data, checked
 *  from the binary. So this masks only the interrupts that live in flash and
 *  leaves the watcher, the ROM DMA counter and the latch alarm running: ROM
 *  selects are applied and the controller's ports answered while flash is
 *  being erased underneath. Core 1 is still parked, because DECtalk runs from
 *  flash -- hence the wait for speech to be idle.
 */
#include "hangrec.h"
#include "tusb.h"
#include "pico/stdio_usb.h"
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/flash.h"
#include "hardware/irq.h"
#include "hardware/structs/nvic.h"
#include "hardware/sync.h"
#include "hardware/xip_cache.h"
#include "fdc.h"
#include "rom_emu.h"
#include "lambdadrum.h"
#include "ls4_proto.h"
#include "cpc_bus.h"
#include "greet.h"
#include "flashdisc.h"

#define FD_SLOT_BYTES  (256u * 1024u)
#define FD_HDR_BYTES   FLASH_SECTOR_SIZE
#define FD_ROM_CFG     (PICO_FLASH_SIZE_BYTES - LD_STORE_BYTES \
                        - ROM_SLOTS * ROM_SIZE - FLASH_SECTOR_SIZE)
#define FD_TOP         (FD_ROM_CFG - FLASH_SECTOR_SIZE)   /* drum_store.c's table */
#define FD_BASE        (FD_TOP - FD_SLOTS * FD_SLOT_BYTES)
#define FD_CFG         (FD_BASE - FLASH_SECTOR_SIZE)
#define FD_CFG_OLD     FD_TOP      /* where the settings were: read, never written */

/*  The slots end where the drum table starts, and the settings sit directly
    beneath them -- the two facts the old layout got wrong between them. */
_Static_assert(FD_BASE + FD_SLOTS * FD_SLOT_BYTES == FD_TOP,
               "the disc slots must end exactly at the drum table");
_Static_assert(FD_CFG + FLASH_SECTOR_SIZE == FD_BASE,
               "the settings sector sits directly below slot 1");
#define FD_DRIVE_CAP   (1024u * 1024u)     /* fdc.c's DSK_CAP: the most it mounts */

#define HDR_MAGIC  0x31534446u   /* "FDS1" */
#define CFG_MAGIC  0x31434446u   /* "FDC1" */
#define META_MAGIC 0x314D4446u   /* "FDM1" */

typedef struct {
    uint32_t magic, len, sum, saves;
    char     label[48];
} fd_hdr_t;

typedef struct {
    uint32_t magic;
    uint8_t  active;            /* the slot the drive's disc came from, 0 none */
    uint8_t  go;                /* answer the controller's reads at boot       */
    uint8_t  vortex;            /* 1: at &FBF6/&FBF7 (Vortex), 0: &FB7E/&FB7F  */
    uint8_t  romfast;           /* 1: the fast ROM select (QS) at boot. Was
                                   pad[1], written as 0 by every firmware
                                   before it -- old settings read "off" --
                                   as vortex, pad[0], read Amstrad */
    uint8_t  dos[2];            /* the ROM slot holding each pair's DOS, for
                                   |DDI1 [0] and |VORTEX [1]; 255 none. Past the
                                   old 8 bytes, where write_sector() padded with
                                   &FF -- so older settings read "none" */
    uint8_t  pad2[2];
    uint32_t dos_sum[2];        /* and what that slot held then (sum32 of the
                                   16 KB): a slot reused for another ROM must
                                   not be armed as a DOS. &FFFFFFFF: unknown */
} fd_cfg_t;

/*  What the disc in the drive IS. Beside it in PSRAM, so it lives exactly as
 *  long as the disc does: through a reflash, not through a power cut. */
typedef struct {
    uint32_t magic;
    uint8_t  slot;              /* 0: not from a slot -- uploaded from the PC   */
    uint8_t  changed;           /* written since it was loaded or saved         */
    uint8_t  pad[2];
    uint32_t len;               /* of the image it describes, as a cross-check  */
} fd_meta_t;

static uint8_t   __uninitialized_psram("dskstage") stage[FD_DRIVE_CAP];
static fd_meta_t __uninitialized_psram("dskmeta")  meta;

static uint8_t  lib_ok;
static fd_cfg_t cfg;
static uint8_t  cfg_dirty;
static uint64_t sram_irqs;          /* allowed to run while flash is busy */

/*  The only SRAM this needs. A program operation cannot take its source from
 *  PSRAM -- XIP is off while it runs -- and the heap has no room for a 4 KB
 *  buffer (a 40 KB malloc panicked the card), so a sector is erased once and
 *  programmed a 256-byte page at a time, refilled from PSRAM in between. */
static uint8_t  page[FLASH_PAGE_SIZE];

static uint32_t last_write_us, n_sector_writes, n_saves, n_loads;
static uint32_t seen_write_gen, seen_image_gen;
static uint32_t seen_getter_gen, getter_at;    /* when the last getter was set up */
static uint32_t seen_served, fetch_at;          /* the last ROM byte served to the CPC */
static uint8_t  motor_was;
static uint32_t motor_at;                       /* when the motor went on */

enum { J_NONE, J_SAVE, J_LOAD, J_ERASE };
static struct {
    uint8_t  op, slot, then_load, from_stage, hdr_ready, verify;
    uint32_t len, sec, gen, acc;
    char     label[48];
} job;
static fd_hdr_t job_hdr;            /* built once per save, in SRAM */

/*  A disc on its way back to the PC: console LR<n>, tools/dskloader.py --get. */
static struct {
    const uint8_t *src;
    uint32_t len, pos, sum, gen;
    uint8_t  slot, on;
} dl;
static uint8_t  status = FD_OK;

/*  ---- the flash -------------------------------------------------------- */

static inline uint32_t slot_off(unsigned n) { return FD_BASE + (n - 1u) * FD_SLOT_BYTES; }
static inline const fd_hdr_t *hdr_of(unsigned n)
{ return (const fd_hdr_t *)(XIP_BASE + slot_off(n)); }
static inline const uint8_t *data_of(unsigned n)
{ return (const uint8_t *)(XIP_BASE + slot_off(n) + FD_HDR_BYTES); }
static inline unsigned span_of(uint32_t len)
{ return (len + FD_HDR_BYTES + FD_SLOT_BYTES - 1u) / FD_SLOT_BYTES; }

static uint32_t sum32(const uint8_t *b, uint32_t n)
{
    uint32_t s = 0;
    for (uint32_t i = 0; i < n; i++) s += b[i];
    return s;
}

static int hdr_valid(unsigned n)
{
    const fd_hdr_t *h = hdr_of(n);
    return h->magic == HDR_MAGIC && h->len && h->len <= FD_DRIVE_CAP
        && n - 1u + span_of(h->len) <= FD_SLOTS;
}

/*  own[k] is the slot whose disc covers slot k, 0 if it is free. Recomputed
 *  whenever it is asked for -- 54 header reads -- rather than cached, so it
 *  can never disagree with the flash. */
static void owners(uint8_t own[FD_SLOTS + 1])
{
    memset(own, 0, FD_SLOTS + 1);
    for (unsigned n = 1; n <= FD_SLOTS; n++) {
        if (own[n] || !hdr_valid(n)) continue;
        const unsigned s = span_of(hdr_of(n)->len);
        for (unsigned k = n; k < n + s; k++) own[k] = (uint8_t)n;
    }
}

/*  Erase one sector and program n bytes of it from src, which may be in
 *  PSRAM; the rest is left erased. See the top of the file for why the
 *  interrupts are masked selectively rather than all at once. */
/*  Mask and unmask the flash-resident interrupts through the NVIC directly.
 *
 *  NOT with irq_set_enabled(), which is what this did first and which wedged
 *  the USB console after every save -- two traps in a row:
 *
 *    * irq_set_enabled(n, true) writes ICPR before ISER, CLEARING whatever
 *      became pending while the line was masked. That is harmless for a
 *      level interrupt, which re-pends, and fatal for a software one, which
 *      does not -- and stdio_usb's worker is a software one.
 *    * stdio_usb wakes that worker from a repeating timer whose callback
 *      says: if the worker's interrupt is disabled, stop repeating. Unmasking
 *      in numeric order brought the timer (IRQ 0-3) back before the worker
 *      (SPARE_IRQ, 46 up); the timer fired at once, found the worker still
 *      masked, and cancelled itself for good. After that USB moved only when
 *      the host poked it, so a fresh connection worked and an open one hung.
 *
 *  So: ICER/ISER only, never ICPR, and the upper word -- where the spare
 *  interrupts are -- re-enabled before the lower one. */
static void mask_flash_irqs(uint32_t saved[2])
{
    saved[0] = nvic_hw->iser[0];
    saved[1] = nvic_hw->iser[1];
    nvic_hw->icer[0] = saved[0] & ~(uint32_t)sram_irqs;
    nvic_hw->icer[1] = saved[1] & ~(uint32_t)(sram_irqs >> 32);
    __dsb();
    __isb();
}

static void unmask_flash_irqs(const uint32_t saved[2])
{
    nvic_hw->iser[1] = saved[1];
    nvic_hw->iser[0] = saved[0];
}

static void write_sector(uint32_t off, const uint8_t *src, uint32_t n)
{
    uint32_t saved[2];
    multicore_lockout_start_blocking();
    mask_flash_irqs(saved);
    flash_range_erase(off, FLASH_SECTOR_SIZE);
    for (uint32_t p = 0; p < FLASH_SECTOR_SIZE; p += FLASH_PAGE_SIZE) {
        bool blank = true;
        for (unsigned k = 0; k < FLASH_PAGE_SIZE; k++) {
            const uint8_t b = (p + k < n) ? src[p + k] : 0xFFu;
            page[k] = b;
            if (b != 0xFFu) blank = false;
        }
        if (!blank) flash_range_program(off + p, page, FLASH_PAGE_SIZE);
    }
    unmask_flash_irqs(saved);
    multicore_lockout_end_blocking();
    hangrec_main_hb++;      /* a flash write is progress: see hangrec.c */
    last_write_us = time_us_32();
    n_sector_writes++;
}

static int sector_same(uint32_t off, const uint8_t *src, uint32_t n)
{
    const uint8_t *f = (const uint8_t *)(XIP_BASE + off);
    if (memcmp(f, src, n)) return 0;
    for (uint32_t k = n; k < FLASH_SECTOR_SIZE; k++) if (f[k] != 0xFFu) return 0;
    return 1;
}

/*  May a sector be written now? Not while speech is playing -- core 1 is
 *  about to be parked -- not in the middle of a getter, whose reply the main
 *  loop is about to stop serving for 45 ms, and not hard on the heels of the
 *  last one, so the mixer and USB get a look in. NOT "is the CPC idle": the
 *  bus keeps being served throughout. */
static int quiet(void)
{
    if (!ls4_speak_idle() || greet_busy()) return 0;

    /*  **Never while the CPC is running code out of one of our ROMs.**
     *
     *  Measured on 2026-11-03, and it is the rule everything else here bends
     *  around: 48 erases with the CPC sitting at BASIC's prompt, running its
     *  own ROM, left the screen untouched; the same 48 with the CPC waiting
     *  in |SAVEFLASHDISC's loop, fetching it from this card, garbled the
     *  screen and froze the machine -- twice. Each erase draws enough current
     *  to be heard on the card's audio output, and what reaches the CPC's
     *  data bus while it happens cannot be trusted. Whatever the mechanism,
     *  the answer is to erase only while nobody is fetching.
     *
     *  So: no ROM byte served for 20 ms, and the drive's motor off -- AMSDOS
     *  turns it off from a ticker event that far-calls into ROM 7, so while
     *  it is on, AMSDOS is due to jump into us. (Capped at ten seconds, in
     *  case something leaves a motor on for good.) */
    if ((uint32_t)(time_us_32() - fetch_at) < 20000u) return 0;
    if (fdc_motor_on() && (uint32_t)(time_us_32() - motor_at) < 10000000u) return 0;
    /*  NOT "is a getter in flight". That was the first version, and it hung
     *  |FLASHDISC: a reply counts as in flight until the CPC has read all
     *  four of its bytes, and a CPC can stop short -- one starved read of the
     *  trailing zero is enough -- after which it stays in flight until the
     *  next getter replaces it. The RSX polls once a frame, so the save found
     *  a getter "in flight" at every look, waited for ever, and the CPC had
     *  to be reset. Even then it stayed stuck, with nothing reading at all.
     *
     *  And a collision is worse than a timeout. A getter's reply advances as
     *  the main loop drains the read events, four at a time; freeze the loop
     *  for 45 ms while the CPC keeps reading and events are lost, the card's
     *  idea of how far the reply got falls behind, and it can serve bytes the
     *  CPC already had. |SAVEFLASHDISC,5 read one as its status and printed
     *  "too big for the drive" over a save that had worked.
     *
     *  So the two take turns. The LSAI ROM polls every 100 ms, and a sector
     *  may start only in the window 5-30 ms after a getter -- after the CPC
     *  has its reply, and early enough that the erase is over before it asks
     *  again. If nobody has asked for 200 ms, nobody is polling, and the
     *  window is always open. */
    const uint32_t since = time_us_32() - getter_at;
    if (since < 5000u) return 0;
    if (since > 30000u && since < 200000u) return 0;
    return (uint32_t)(time_us_32() - last_write_us) >= 40000u;
}

/*  ---- what the drive holds ---------------------------------------------- */

static void set_meta(unsigned slot, int changed)
{
    meta.magic   = META_MAGIC;
    meta.slot    = (uint8_t)slot;
    meta.changed = (uint8_t)(changed ? 1 : 0);
    meta.len     = fdc_image_len();
    xip_cache_clean_all();              /* PSRAM: or a reset forgets it */
}

static void set_active(unsigned slot)
{
    if (cfg.active != slot) { cfg.active = (uint8_t)slot; cfg_dirty = 1; }
}

/*  lib_ok first: PSRAM keeps its disc, and this record of where it came
 *  from, across a reflash -- so the 664/6128 build, its library off, said a
 *  disc from the 464 session was "in the drive" (2026-11-06). */
unsigned flashdisc_drive_slot(void)
{
    return (lib_ok && fdc_image_len() && meta.magic == META_MAGIC) ? meta.slot : 0u;
}

int flashdisc_drive_changed(void)
{
    return lib_ok && fdc_image_len() && meta.magic == META_MAGIC && meta.changed;
}

/*  Notice what happened to the drive since the last pass: the CPC wrote to
 *  the disc, or a disc went in that this file did not put there. */
static void track(void)
{
    if (fdc_image_gen() != seen_image_gen) {
        seen_image_gen = fdc_image_gen();
        set_meta(0, 1);                 /* an upload from the PC: no slot */
    }
    if (fdc_write_gen() != seen_write_gen) {
        seen_write_gen = fdc_write_gen();
        if (!meta.changed) set_meta(meta.slot, 1);
    }
}

/*  ---- the jobs ----------------------------------------------------------- */

static uint8_t room(unsigned n, uint32_t len)
{
    uint8_t own[FD_SLOTS + 1];
    if (n < 1 || n > FD_SLOTS) return FD_BADSLOT;
    if (len > FD_DRIVE_CAP) return FD_TOOBIG;
    const unsigned s = span_of(len);
    if (n - 1u + s > FD_SLOTS) return FD_NOROOM;
    owners(own);
    if (own[n] && own[n] != n) return FD_BADSLOT;      /* inside a bigger disc */
    for (unsigned k = n + 1; k < n + s; k++)
        if (own[k] && own[k] != n) return FD_NOROOM;   /* would run over one */
    return FD_OK;
}

static void begin_save(unsigned n, int from_stage, uint32_t len, const char *label)
{
    memset(&job, 0, sizeof job);
    job.op = J_SAVE;
    job.slot = (uint8_t)n;
    job.from_stage = (uint8_t)(from_stage ? 1 : 0);
    job.len = len;
    job.gen = fdc_write_gen();
    strncpy(job.label, label ? label : "", sizeof job.label - 1u);
    status = FD_BUSY;
}

/*  A load checks the slot BEFORE the drive gives up its disc: it copies into
 *  the drive's own PSRAM, so a slot found damaged afterwards would already
 *  have cost the working copy, unsaved changes and all -- and a save cut off
 *  between its data and its header leaves exactly such a slot.
 *
 *  As part of the job, a slice a pass, and NOT in the request. It was in the
 *  request first, and reading 190 KB of flash there took longer than the
 *  LSAI ROM's getter waits for an answer: the getter timed out, the RSX read
 *  255 as "this card has no flash discs", and the load went ahead anyway. */
static void begin_load(unsigned n)
{
    memset(&job, 0, sizeof job);
    job.op = J_LOAD;
    job.slot = (uint8_t)n;
    job.len = hdr_of(n)->len;
    job.verify = 1;
    status = FD_BUSY;
}

static void finish(uint8_t result)
{
    job.op = J_NONE;
    status = result;
}

static void step_save(void)
{
    const uint8_t *src = job.from_stage ? stage : fdc_image_data();
    const uint32_t nsec = (job.len + FLASH_SECTOR_SIZE - 1u) / FLASH_SECTOR_SIZE;

    /*  A snapshot of the drive only means something between commands. */
    if (!job.from_stage && fdc_image_busy()) return;

    unsigned looked = 0;
    while (job.sec < nsec) {
        const uint32_t at  = job.sec * FLASH_SECTOR_SIZE;
        const uint32_t n   = job.len - at < FLASH_SECTOR_SIZE ? job.len - at
                                                              : FLASH_SECTOR_SIZE;
        const uint32_t off = slot_off(job.slot) + FD_HDR_BYTES + at;
        if (!sector_same(off, src + at, n)) {
            if (!quiet()) return;       /* this sector again, next pass */
            write_sector(off, src + at, n);
            job.sec++;
            return;
        }
        job.sec++;
        if (++looked >= 4u) return;     /* 16 KB compared: keep the pass short */
    }

    /*  Every data sector matches. If the CPC wrote to the drive meanwhile,
     *  the copy may be torn across that write: go round once more. */
    if (!job.from_stage && fdc_write_gen() != job.gen) {
        job.gen = fdc_write_gen();
        job.sec = 0;
        job.hdr_ready = 0;
        return;
    }

    /*  The header last, with the sum of the bytes as they now are in flash. */
    if (!job.hdr_ready) {
        const fd_hdr_t *old = hdr_of(job.slot);
        memset(&job_hdr, 0, sizeof job_hdr);
        job_hdr.magic = HDR_MAGIC;
        job_hdr.len   = job.len;
        job_hdr.sum   = sum32(data_of(job.slot), job.len);
        job_hdr.saves = (old->magic == HDR_MAGIC ? old->saves : 0u) + 1u;
        strncpy(job_hdr.label, job.label, sizeof job_hdr.label - 1u);
        job.hdr_ready = 1;
        /*  Nothing changed at all: leave the header alone, saves and all.
         *  |FLASHDISC on an unchanged disc then costs no erase whatever. */
        if (old->magic == HDR_MAGIC && old->len == job_hdr.len
            && old->sum == job_hdr.sum
            && !strncmp(old->label, job_hdr.label, sizeof job_hdr.label))
            job.hdr_ready = 2;
    }
    if (job.hdr_ready == 1) {
        if (!quiet()) return;
        write_sector(slot_off(job.slot), (const uint8_t *)&job_hdr, sizeof job_hdr);
    }

    n_saves++;
    if (!job.from_stage) {
        set_meta(job.slot, 0);
        set_active(job.slot);
    }
    if (job.then_load) { begin_load(job.then_load); return; }
    finish(FD_OK);
}

/*  A load's slice a pass. It was 32 KB, plus one sum over the whole image at
 *  the end -- milliseconds a pass in which the bus loop did not run, while
 *  the ROM's |LOADFLASHDISC wait was polling the card. Read reports were lost
 *  in those gaps and a getter's reply wedged the port (cpc_bus.c has that
 *  story). 4 KB keeps a pass well under a millisecond; the sum is taken a
 *  slice at a time from what landed in PSRAM, so it still checks the copy. */
#define LOAD_SLICE 4096u

static void step_load(void)
{
    if (job.verify) {
        uint32_t k = job.len - job.sec;
        if (k > LOAD_SLICE) k = LOAD_SLICE;
        job.acc += sum32(data_of(job.slot) + job.sec, k);
        job.sec += k;
        if (job.sec < job.len) return;
        if (job.acc != hdr_of(job.slot)->sum) { finish(FD_DAMAGED); return; }
        uint32_t cap;
        (void)fdc_image_buffer(&cap);   /* the drive is empty from here */
        job.verify = 0;
        job.sec = 0;
        job.acc = 0;
        return;
    }
    uint8_t *dst = (uint8_t *)(uintptr_t)fdc_image_data();
    uint32_t n = job.len - job.sec;
    if (n > LOAD_SLICE) n = LOAD_SLICE;
    memcpy(dst + job.sec, data_of(job.slot) + job.sec, n);
    job.acc += sum32(dst + job.sec, n); /* what landed, read back from PSRAM */
    job.sec += n;
    if (job.sec < job.len) return;

    if (job.acc != hdr_of(job.slot)->sum) { finish(FD_DAMAGED); return; }
    if (!fdc_image_commit(job.len))                    { finish(FD_DAMAGED); return; }
    seen_image_gen = fdc_image_gen();   /* ours, not an upload */
    seen_write_gen = fdc_write_gen();
    set_meta(job.slot, 0);
    set_active(job.slot);
    n_loads++;
    finish(FD_OK);
}

static void step_erase(void)
{
    if (!quiet()) return;
    write_sector(slot_off(job.slot), (const uint8_t *)"", 0);
    if (flashdisc_drive_slot() == job.slot) set_meta(0, 1);
    if (cfg.active == job.slot) set_active(0);
    finish(FD_OK);
}

/*  ---- the requests ------------------------------------------------------- */

uint8_t flashdisc_load(unsigned n)
{
    uint8_t own[FD_SLOTS + 1];
    if (!lib_ok) return FD_NOLIB;
    if (job.op != J_NONE || dl.on) return FD_BUSY;
    if (n < 1 || n > FD_SLOTS) return FD_BADSLOT;
    owners(own);
    if (own[n] != n) return own[n] ? FD_BADSLOT : FD_EMPTY;

    /*  Like ejecting a real disc: what was written to it is part of it, so it
     *  goes back to its slot before the new one goes in. A disc that never
     *  came from a slot -- uploaded from the PC -- has nowhere to go back to,
     *  and the PC still has the original. */
    const unsigned home = flashdisc_drive_slot();
    if (home && meta.changed && home != n) {
        if (fdc_image_busy()) return FD_BUSY;
        const uint32_t len = fdc_image_len();
        char label[48];
        strncpy(label, hdr_of(home)->label, sizeof label - 1u);
        label[sizeof label - 1u] = 0;
        fdc_image_eject();              /* empty while it goes back */
        begin_save(home, 0, len, label);
        job.then_load = (uint8_t)n;
        return FD_WRITEBACK;            /* so the RSX does not wait on it */
    }
    begin_load(n);
    return FD_OK;
}

uint8_t flashdisc_save(unsigned n)
{
    if (!lib_ok) return FD_NOLIB;
    if (job.op != J_NONE || dl.on) return FD_BUSY;
    const uint32_t len = fdc_image_len();
    if (!len) return FD_NODISC;
    const unsigned home = flashdisc_drive_slot();
    if (n == 0) { n = home; if (!n) return FD_NOHOME; }
    const uint8_t r = room(n, len);
    if (r) return r;
    /*  Keep a name: the slot's own if it has one, else the disc's home's. */
    const char *label = hdr_valid(n) ? hdr_of(n)->label
                      : (home && hdr_valid(home)) ? hdr_of(home)->label
                      : "saved from the drive";
    char copy[48];
    strncpy(copy, label, sizeof copy - 1u);
    copy[sizeof copy - 1u] = 0;
    begin_save(n, 0, len, copy);
    return FD_OK;
}

uint8_t flashdisc_erase(unsigned n)
{
    uint8_t own[FD_SLOTS + 1];
    if (!lib_ok) return FD_NOLIB;
    if (job.op != J_NONE || dl.on) return FD_BUSY;
    if (n < 1 || n > FD_SLOTS) return FD_BADSLOT;
    owners(own);
    if (own[n] != n) return own[n] ? FD_BADSLOT : FD_EMPTY;
    memset(&job, 0, sizeof job);
    job.op = J_ERASE;
    job.slot = (uint8_t)n;
    status = FD_BUSY;
    return FD_OK;
}

uint8_t *flashdisc_stage(uint32_t *cap)
{
    if (cap) *cap = lib_ok ? FD_DRIVE_CAP : 0u;
    return lib_ok && job.op == J_NONE ? stage : 0;
}

uint8_t flashdisc_store(unsigned n, uint32_t len, const char *label)
{
    if (!lib_ok) return FD_NOLIB;
    if (job.op != J_NONE || dl.on) return FD_BUSY;
    const uint8_t r = room(n, len);
    if (r) return r;
    xip_cache_clean_all();              /* the stage is PSRAM too */
    begin_save(n, 1, len, label);
    return FD_OK;
}

uint8_t flashdisc_status(void) { return lib_ok ? status : FD_NOLIB; }

void flashdisc_set_go(int on)
{
    const uint8_t g = (uint8_t)(on ? 1 : 0);
    if (cfg.go != g) { cfg.go = g; cfg_dirty = 1; }
}

void flashdisc_set_vortex(int on)
{
    const uint8_t v = (uint8_t)(on ? 1 : 0);
    if (cfg.vortex != v) { cfg.vortex = v; cfg_dirty = 1; }
}

void flashdisc_set_romfast(int on)
{
    const uint8_t v = (uint8_t)(on ? 1 : 0);
    if (cfg.romfast != v) { cfg.romfast = v; cfg_dirty = 1; }
}

uint8_t flashdisc_slot_info(unsigned n)
{
    uint8_t own[FD_SLOTS + 1];
    if (!lib_ok || n < 1 || n > FD_SLOTS) return 0;
    owners(own);
    if (!own[n]) return 0;
    if (own[n] != n) return 254;
    return (uint8_t)span_of(hdr_of(n)->len);
}

const char *flashdisc_label(unsigned n)
{
    if (!lib_ok || n < 1 || n > FD_SLOTS || !hdr_valid(n)) return "";
    return hdr_of(n)->label[sizeof hdr_of(n)->label - 1u] ? "" : hdr_of(n)->label;
}

uint32_t flashdisc_slot_len(unsigned n)
{
    return (lib_ok && n >= 1 && n <= FD_SLOTS && hdr_valid(n)) ? hdr_of(n)->len : 0u;
}

/*  ---- the CPC's side: &D0, &80+sub, n (ls4_proto.c); sub 0 is the job ----- */

static uint8_t label_slot, label_i;

/*  |DDI1 and |VORTEX: one DOS world or the other, switched whole.
 *
 *  A DOS whose controller is not where it looks crashes at its next disc
 *  access and at every boot -- measured 2026-11-13: VDOS patched to &FBF6,
 *  the drive moved to &FB7E by the first |DDI1, which only moved the port,
 *  and the 464 would not start again until the console's VX moved it back.
 *  So the switch moves the drive AND the DOS ROM together, and the RSX then
 *  resets the CPC from RAM (rom/lsairom.asm), leaving the card alone while
 *  the new settings reach flash.
 *
 *  n == 2 just asks: 0 or 1, the pair in use. Otherwise bit 0 is the pair
 *  (0 the DDI-1's &FB7E, 1 the Vortex F1-S/D's &FBF6) and bit 7 says bits
 *  4-6 name the slot holding that pair's DOS; without it, the slot named
 *  last time. That slot answers ROM 7 (on a 664/6128, a free number below 7:
 *  the machine's AMSDOS has 7 and the card never answers it), any other ROM
 *  7 and the other pair's DOS go silent, the drive moves, GO comes on, and
 *  all of it is remembered.
 *
 *  The answer: &80 | slot << 4 | pair when done, else SW_* below. */
#define SW_NOSLOT 0x40u     /* no slot named, none remembered for this pair  */
#define SW_664    0x41u     /* |DDI1 on the 664/6128 build: &FB7E is theirs  */
#define SW_EMPTY  0x42u     /* no ROM in that slot                           */
#define SW_NONUM  0x43u     /* 664/6128: no ROM number 1-6 free for it       */

/*  Does slot still hold the ROM that was named for this pair? A remembered
 *  slot NUMBER goes stale the moment ROMs are moved about -- on 2026-11-13
 *  Parados went into slot 4 over the Lisp core, and slot 2's VDOS was due to
 *  make way for it -- and arming whatever now sits there as ROM 7 is the
 *  same crash at boot that the switch exists to prevent. So the slot is
 *  remembered with a sum of its 16 KB, and only a match counts. */
static int dos_still_there(unsigned pair)
{
    const unsigned slot = cfg.dos[pair];
    if (slot >= ROM_SLOTS) return 0;
    const uint8_t *img = ld_rom_image(slot);
    return img && sum32(img, 16384u) == cfg.dos_sum[pair];
}

static uint8_t drive_switch(uint8_t n)
{
    if (n == 2u) return (uint8_t)fdc_vortex();
    const unsigned pair = n & 1u;
    const unsigned slot = (n & 0x80u) ? ((n >> 4) & 7u) : cfg.dos[pair];
    if (slot >= ROM_SLOTS) return SW_NOSLOT;
    if (!(n & 0x80u) && !dos_still_there(pair)) return SW_NOSLOT;   /* moved */
#ifdef LS4_CPC_664_6128
    if (!pair) return SW_664;
#endif
    const uint8_t *img = ld_rom_image(slot);
    if (!img || (img[0] & 0x7Fu) > 2u) return SW_EMPTY;     /* 0-2: a ROM */

    uint8_t num = 7u;
#ifdef LS4_CPC_664_6128
    num = ld_rom_number(slot);
    if (num == ROM_NUM_NONE || num == 7u) {
        num = ROM_NUM_NONE;
        for (uint8_t k = 6u; k >= 1u && num == ROM_NUM_NONE; k--) {
            bool used = false;
            for (unsigned s = 0; s < ROM_SLOTS; s++)
                if (s != slot && ld_rom_number(s) == k) used = true;
            if (!used) num = k;
        }
        if (num == ROM_NUM_NONE) return SW_NONUM;
    }
#endif
    /*  The other pair's DOS first: a VDOS patched to &FBF6 left armed at
        any number would look for a controller that is no longer there. Only
        if that slot still holds it -- otherwise it is some other ROM now. */
    const unsigned other = cfg.dos[pair ^ 1u];
    if (other != slot && dos_still_there(pair ^ 1u))
        ld_rom_set_number(other, ROM_NUM_NONE);
    for (unsigned s = 0; s < ROM_SLOTS; s++)
        if (s != slot && ld_rom_number(s) == num) ld_rom_set_number(s, ROM_NUM_NONE);
    ld_rom_set_number(slot, num);

    const uint32_t sum = sum32(img, 16384u);
    if (cfg.dos[pair] != slot || cfg.dos_sum[pair] != sum) {
        cfg.dos[pair] = (uint8_t)slot; cfg.dos_sum[pair] = sum; cfg_dirty = 1;
    }
    fdc_set_vortex((int)pair);
    fdc_reads(1);
    flashdisc_set_vortex(fdc_vortex());
    flashdisc_set_go(fdc_reads_on());
    printf("fdc: %s -- drive at &%04X, slot %u is ROM %u\n",
           fdc_vortex() ? "Vortex" : "DDI-1", (unsigned)FDC_MSR, slot, num);
    return (uint8_t)(0x80u | (slot << 4) | (unsigned)fdc_vortex());
}

uint8_t ls4_flashdisc_cmd(uint8_t sub, uint8_t n)
{
    switch (sub) {
    case 1: return flashdisc_load(n);
    case 2: return flashdisc_save(n);
    case 3: return flashdisc_slot_info(n);
    case 4: return flashdisc_erase(n);
    case 5: label_slot = n; label_i = 0;
            return (uint8_t)strlen(flashdisc_label(n));
    case 6: {
        const char *l = flashdisc_label(label_slot);
        const char ch = l[label_i];
        if (!ch) return 0;
        label_i++;
        return (ch < 32 || ch > 126) ? (uint8_t)'?' : (uint8_t)ch;
    }
    case 7: return (uint8_t)flashdisc_drive_slot();
    case 8: return (uint8_t)flashdisc_drive_changed();
    /*  |DDI1 and |VORTEX -- see drive_switch(). Works without the library:
     *  the 664/6128 build is where the Vortex drive matters most. */
    case 12: return drive_switch(n);
    case 9: return job.op;              /* 0 none, 1 saving, 2 loading, 3 erasing */
    case 10: return job.slot;
    case 11: {                          /* how far, in percent */
        const uint32_t total = job.op == J_SAVE ? (job.len + 4095u) / 4096u
                             : job.op == J_LOAD ? job.len : 0u;
        if (!total) return 0;
        const uint32_t pct = (job.sec * 100u) / total;
        return (uint8_t)(pct > 100u ? 100u : pct);
    }
    default: return FD_NOLIB;
    }
}

uint8_t ls4_flashdisc_status(void) { return flashdisc_status(); }

/*  ---- the main loop ------------------------------------------------------- */

/*  ---- a disc back to the PC ------------------------------------------------
 *
 *  LR<n> on the console: flash disc n, or with 0 the drive's working copy --
 *  which is the one place a disc the CPC saved to exists until it goes back
 *  to a slot. As hex, because the console turns \n into \r\n and a binary
 *  stream would not survive it:
 *
 *      fd: R <n> <length> <label>
 *      fd: x <48 hex digits>          24 bytes a line, as many lines as needed
 *      fd: R end <byte sum> <ok | changed>
 *
 *  One line per main-loop pass, and only when the USB transmit buffer -- 64
 *  bytes at full speed -- has room for all of it: a console nobody is reading
 *  would otherwise hold the loop that serves the CPC for half a second a
 *  line. "changed" means the CPC wrote to the drive while it was being read.
 *  Flash jobs wait while it runs, so a slot cannot change underneath it. */
#define DL_LINE 24u

uint8_t flashdisc_download(unsigned n)
{
    const char *label = "";
    if (dl.on) return FD_BUSY;
    if (n == 0) {
        if (!fdc_image_len()) return FD_NODISC;
        dl.src = fdc_image_data();
        dl.len = fdc_image_len();
        dl.gen = fdc_write_gen();
        label  = "the drive";
    } else {
        uint8_t own[FD_SLOTS + 1];
        if (!lib_ok) return FD_NOLIB;
        if (job.op != J_NONE || dl.on) return FD_BUSY;
        if (n > FD_SLOTS) return FD_BADSLOT;
        owners(own);
        if (own[n] != n) return own[n] ? FD_BADSLOT : FD_EMPTY;
        dl.src = data_of(n);
        dl.len = hdr_of(n)->len;
        label  = flashdisc_label(n);
    }
    dl.slot = (uint8_t)n; dl.pos = 0; dl.sum = 0; dl.on = 1;
    printf("fd: R %u %u %s\n", n, (unsigned)dl.len, label);
    return FD_OK;
}

static void dl_step(void)
{
    static const char hex[] = "0123456789abcdef";
    char line[8 + 2 * DL_LINE];
    if (!dl.on) return;
    if (dl.pos >= dl.len) {
        const int changed = dl.slot == 0 && fdc_write_gen() != dl.gen;
        printf("fd: R end %08x %s\n", (unsigned)dl.sum, changed ? "changed" : "ok");
        dl.on = 0;
        return;
    }
    if (!stdio_usb_connected() || tud_cdc_write_available() < (uint32_t)(sizeof line + 2u))
        return;
    uint32_t k = dl.len - dl.pos;
    if (k > DL_LINE) k = DL_LINE;
    unsigned at = 0;
    line[at++] = 'f'; line[at++] = 'd'; line[at++] = ':'; line[at++] = ' ';
    line[at++] = 'x'; line[at++] = ' ';
    for (uint32_t i = 0; i < k; i++) {
        const uint8_t b = dl.src[dl.pos + i];
        dl.sum += b;
        line[at++] = hex[b >> 4]; line[at++] = hex[b & 15u];
    }
    line[at] = 0;
    puts(line);
    dl.pos += k;
}

int flashdisc_downloading(void) { return dl.on; }

void flashdisc_tick(void)
{
    dl_step();
    if (!lib_ok) return;
    if (ls4_proto_getter_gen() != seen_getter_gen) {
        seen_getter_gen = ls4_proto_getter_gen();
        getter_at = time_us_32();
    }
    if (ld_rom_served_count() != seen_served) {
        seen_served = ld_rom_served_count();
        fetch_at = time_us_32();
    }
    if (fdc_motor_on() && !motor_was) motor_at = time_us_32();
    motor_was = (uint8_t)fdc_motor_on();
    track();
    switch (job.op) {
    case J_SAVE:  step_save();  return;
    case J_LOAD:  step_load();  return;
    case J_ERASE: step_erase(); return;
    default: break;
    }
    if (cfg_dirty && quiet()) {
        cfg_dirty = 0;
        write_sector(FD_CFG, (const uint8_t *)&cfg, sizeof cfg);
    }
}

void flashdisc_init(void)
{
    extern char __flash_binary_end;
    const uint32_t fw_end = (uint32_t)(uintptr_t)&__flash_binary_end - XIP_BASE;

    sram_irqs = cpc_bus_sram_irqs() | (1ull << DMA_IRQ_1);   /* rom_dma_isr */
#ifdef LS4_CPC_664_6128
    /*  The machine's own drive is the drive. The slots are not touched --
     *  not read, not written -- so they are all still there when the card
     *  goes back into a 464 with the 464 firmware. */
    lib_ok = 0;
    /*  The card's drive is a Vortex F1-S/D here, at &FBF6/&FBF7 -- what VDOS
     *  2.11 drives beside the machine's own controller -- and GO is on, since
     *  nothing on a 664/6128 touches those two ports unless a VDOS in a slot
     *  does. The image comes from the PC (tools/dskloader.py) into PSRAM. */
    fdc_set_vortex(1);
    fdc_reads(1);
    /*  Claimed now: FutureOS tests &FBF6 once at |OS, and nothing on a
     *  664/6128 uses the card's drive before it (see fdc_claim). */
    fdc_claim();
    puts("flashdisc: off -- this firmware is for the CPC 664/6128, "
         "whose own drive is the drive; the card's is a Vortex drive "
         "at &FBF6/&FBF7 for VDOS 2.11");
#ifndef NO_ROM_EMU
    /*  The fast ROM select as the 464 firmware left it (QS). READ, never
     *  written, from this build: the settings sector stays the 464's, and
     *  QS here lasts until the card restarts. Without it FutureOS's desktop
     *  garbles (docs/futureos.md, gotcha 1). A sector that is not the
     *  settings -- firmware grown over it, erased flash -- fails the magic
     *  and changes nothing. */
    {
        const fd_cfg_t *c = (const fd_cfg_t *)(XIP_BASE + FD_CFG);
        if (fw_end <= FD_CFG && c->magic == CFG_MAGIC && c->romfast == 1u) {
            ld_rom_fast_select(1);
            if (ld_rom_fast_select_on())
                puts("rom: fast ROM select on, as the 464 firmware left it");
        }
    }
#endif
    return;
#endif
    lib_ok = fw_end <= FD_CFG;
    if (!lib_ok) {
        printf("flashdisc: the firmware ends at %u and the library starts at %u"
               " -- library disabled\n", (unsigned)fw_end, (unsigned)FD_CFG);
        fdc_reads(1);
        return;
    }

    const fd_cfg_t *c = (const fd_cfg_t *)(XIP_BASE + FD_CFG);
    const fd_cfg_t *o = (const fd_cfg_t *)(XIP_BASE + FD_CFG_OLD);
    if (c->magic == CFG_MAGIC) cfg = *c;
    else if (o->magic == CFG_MAGIC) {
        /*  Settings written by firmware from before the move, still in the
            drum table's sector because nothing has saved a table since.
            Carry them down; the old sector is left to the table. */
        cfg = *o;
        cfg_dirty = 1;
        puts("flashdisc: settings moved below the disc slots");
    }
    else { cfg.magic = CFG_MAGIC; cfg.active = 0; cfg.go = 1;     /* fresh flash */
           cfg.dos[0] = cfg.dos[1] = 0xFFu;
           cfg.dos_sum[0] = cfg.dos_sum[1] = 0xFFFFFFFFu; }
    if (cfg.active > FD_SLOTS) cfg.active = 0;
    if (cfg.vortex > 1) cfg.vortex = 0;
    fdc_set_vortex(cfg.vortex);
    fdc_reads(cfg.go);
#ifndef NO_ROM_EMU
    /*  The fast ROM select as it was left (QS). Only an explicit 1 turns it
        on: older settings hold 0 here, and erased flash would read &FF. */
    if (cfg.romfast == 1u) {
        ld_rom_fast_select(1);
        if (ld_rom_fast_select_on()) puts("rom: fast ROM select on, as it was left");
    }
#endif

    seen_write_gen = fdc_write_gen();
    seen_image_gen = fdc_image_gen();
    if (fdc_image_len()) {
        /*  PSRAM kept its disc -- a reflash or a card reset -- and that is the
         *  working copy, unsaved changes and all. Trust what is recorded about
         *  it only if it describes this image. */
        if (meta.magic != META_MAGIC || meta.len != fdc_image_len()
            || meta.slot > FD_SLOTS)
            set_meta(0, 1);
        if (meta.slot)
            printf("flashdisc: kept the disc in the drive (flash disc %u%s)\n",
                   meta.slot, meta.changed ? ", changed" : "");
        else
            puts("flashdisc: kept the disc in the drive (not from a slot)");
    } else if (cfg.active && hdr_valid(cfg.active)) {
        /*  PSRAM lost it: a power cut. The disc is the one it came from. */
        begin_load(cfg.active);
        while (job.op == J_LOAD) step_load();
        printf("flashdisc: flash disc %u in the drive%s\n", cfg.active,
               status == FD_OK ? "" : " -- FAILED, it is damaged");
    } else {
        set_meta(0, 0);
    }
}

void flashdisc_list(void)
{
    uint8_t own[FD_SLOTS + 1];
    static const char *what[] = { "idle", "saving", "loading", "erasing" };
    if (!lib_ok) { puts("fd: library disabled"); return; }
    owners(own);
    printf("fd: %u slots of %u KB at %08x; drive: ", FD_SLOTS,
           FD_SLOT_BYTES / 1024u, (unsigned)FD_BASE);
    if (!fdc_image_len())             printf("empty");
    else if (flashdisc_drive_slot())  printf("flash disc %u%s", flashdisc_drive_slot(),
                                             flashdisc_drive_changed() ? ", changed" : "");
    else                              printf("not from a slot");
    printf("; go %s; job %s", cfg.go ? "on" : "off", what[job.op & 3u]);
    if (job.op == J_SAVE) printf(" %u (%u/%u)", job.slot, (unsigned)job.sec,
                                 (unsigned)((job.len + 4095u) / 4096u));
    printf("; status %u; %u sector writes, %u saves, %u loads\n", status,
           (unsigned)n_sector_writes, (unsigned)n_saves, (unsigned)n_loads);
    /*  What quiet() is looking at, so a job that will not move says why. */
    printf("fd: gate: speech %s, greeting %s, ROM fetch %u ms ago, motor %s,"
           " getter %u ms ago, last write %u ms ago\n",
           ls4_speak_idle() ? "idle" : "BUSY", greet_busy() ? "BUSY" : "done",
           (unsigned)((time_us_32() - fetch_at) / 1000u),
           fdc_motor_on() ? "ON" : "off",
           (unsigned)((time_us_32() - getter_at) / 1000u),
           (unsigned)((time_us_32() - last_write_us) / 1000u));
    for (unsigned n = 1; n <= FD_SLOTS; n++) {
        if (own[n] != n) continue;
        const fd_hdr_t *h = hdr_of(n);
        printf("fd %u %u %u %08x %u %s\n", n, span_of(h->len), (unsigned)h->len,
               (unsigned)h->sum, (unsigned)h->saves, flashdisc_label(n));
        cpc_bus_poll();
    }
    puts("fd end");
}
