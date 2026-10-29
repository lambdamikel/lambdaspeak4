/* LambdaDrum: polyphonic PCM sample playback.
   LambdaSpeak 4, GPL-3.

   LambdaSpeak 3 kept its samples in a 128 KB SPI EEPROM (a 25LC1024) and read
   one byte per SPI transaction inside the audio loop, which is what limited it
   to four voices at around 16 kHz. Here the store is memory-mapped, so neither
   limit applies -- but the wire protocol, the addressing and the mixing are
   reproduced exactly, so existing software and sample disks behave as before.

   See docs/stage5-lambdadrum.md for the reverse-engineered protocol. */
#ifndef LS4_LAMBDADRUM_H
#define LS4_LAMBDADRUM_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

/* The protocol's page is 512 bytes -- two 256-byte EEPROM pages, which is
   where LambdaSpeak 3's "<< 1" came from. 256 pages is the whole 128 KB, and
   one byte of page number is the protocol's ceiling. */
#define LD_PAGE_BYTES   512u
#define LD_STORE_PAGES  256u
#define LD_STORE_BYTES  (LD_PAGE_BYTES * LD_STORE_PAGES)

/* Four was an EEPROM-bandwidth limit, not a musical one. */
#define LD_MAX_VOICES   8u
#define LD_MAX_SAMPLES  64u

/* Where the samples live. The default is a static buffer; the firmware
   overrides this to point at flash, and the host harness at a loaded file.
   Sample data is unsigned 8-bit with 127 as silence, as it was on the
   EEPROM, and a part-used page is padded with 127. */
const uint8_t *ld_store(void);

/* Upload into the store. The firmware buffers in SRAM and commits to flash in
   one burst, because the RP2350 cannot execute from flash while it is being
   written and a per-page commit would stall audio mid-upload. */
void ld_store_write(uint32_t byte_offset, const uint8_t *data, uint32_t n);

/*  Flash is NOT written by ld_store_write(). It stages into SRAM and these
    two finish the job, because an erase cannot happen while the CPC is
    executing from a card-served ROM:

    erasing a sector parks both cores and disables interrupts for tens of
    milliseconds, and the upper-ROM select is handled in the write interrupt.
    The CPC takes an interrupt of its own every 1/300 s, and coming back from
    it needs that mapping re-evaluated -- so a |PCMUP of 34 pages, which used
    to erase and reprogram 34 times mid-transfer, returned the CPC into a ROM
    that was not there. It crashed partway through the second half of the
    Ghostbusters sample every time.

    So the main loop commits when the bus has been quiet for long enough that
    the CPC cannot be inside one of our RSXs. Reads still come from flash
    while a commit is pending, which means a program that uploads and plays in
    the same breath hears what was there before; a human pressing the next key
    is several hundred milliseconds too slow to notice. */
int  ld_store_commit_pending(void);
void ld_store_commit(void);

/*  Mark the whole store for erasing. Deferred like everything else, and a
    plain erase rather than 128 KB of 0xFF written through the staging buffer
    -- that is what a flash erase leaves anyway. */
void ld_store_erase(void);

/* One entry per sample for note mode, which needs to know what a sample
   actually is -- raw page numbers cannot say what pitch they sound at. */
typedef struct {
    uint8_t  start_page;
    uint8_t  n_pages;
    uint16_t native_rate;   /* Hz the sample was recorded at */
    uint8_t  root_note;     /* MIDI note it sounds at when played at that rate */
} ld_sample_t;

/*  The sample table, persisted. Implemented by the firmware's store
    (firmware/drum_store.c); the host harness has no flash and does not need
    them. ld_table_set() also pushes the entry into the engine, so it is the
    one way to populate the table. */
void        ld_table_set(unsigned i, const ld_sample_t *s, const char *name);
int         ld_table_get(unsigned i, ld_sample_t *out);
const char *ld_table_name(unsigned i);
int         ld_table_count(void);
void        ld_table_save(void);
int         ld_table_load(void);      /* entries restored, 0 if none stored */

void ld_init(uint32_t output_rate);
void ld_set_voices(unsigned n);          /* 1..LD_MAX_VOICES */
unsigned ld_voices(void);                /* how many are live right now */
void ld_set_sample(unsigned i, const ld_sample_t *s);
void ld_stop_all(void);

/* The three ways to ask for a pitch, in order of increasing comfort. Each
   triggers `voice` (0-based) with the given sample region. */

/* 1. Legacy &FA-&FD. `speed` is an inter-sample delay in 2.5 MHz ticks, so
      the rate is 2500000/speed -- a 1/n series that is musically uneven and
      was never tied to the rate a sample was recorded at. Bit-compatible. */
void ld_trigger_legacy(unsigned voice, uint8_t start_page, uint8_t n_pages,
                       uint8_t speed);

/* 2. Calibrated &B0-&B3. The rate byte is Hz/125, so 128 means 16 kHz and a
      16 kHz sample plays at its recorded pitch. */
void ld_trigger_hz(unsigned voice, uint8_t start_page, uint8_t n_pages,
                   uint8_t rate_div125);

/* 3. Note &B8. Pitch comes from the sample table: the sample's native rate
      shifted by (note - root_note) semitones. `sample` is a 0-based index
      here; on the wire it is 1-based, because a parameter byte can never be
      0. Velocity 0 means 255. */
void ld_trigger_note(unsigned voice, uint8_t sample, uint8_t note,
                     uint8_t velocity);

/* One mixed sample, at the output rate given to ld_init. Voices are summed
   and clipped exactly as LambdaSpeak 3 did -- that clipping is part of how it
   sounds -- then scaled to 16 bits for the digital mixer. */
int16_t ld_next_sample(void);

int      ld_active_voices(void);
uint32_t ld_voice_rate(unsigned voice);   /* Hz, for tests and diagnostics */

#ifdef __cplusplus
}
#endif
#endif
