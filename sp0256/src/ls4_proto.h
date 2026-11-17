/* LambdaSpeak control-byte protocol, as seen at CPC I/O port &FBEE / &FBFE.
   LambdaSpeak 4, GPL-3.

   Bytes the CPC writes are either content (< 128) or control bytes (>= 128),
   which is LambdaSpeak 3's dispatcher convention. This layer is deliberately
   free of any hardware dependency so it can be exercised on a PC -- see
   host/cpc_stream.c -- before a CPC is anywhere near it. */
#ifndef LS4_PROTO_H
#define LS4_PROTO_H
#include <stdint.h>
#include "allophone_map.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    LS4_MODE_SSA1_SP0 = 0,   /* &E2  authentic SSA-1, SP0256 emulation      */
    LS4_MODE_DK_SP0,         /* &E1  authentic DK'tronics, SP0256 emulation */
    LS4_MODE_SSA1_EMU,       /* &ED  SSA-1 allophones spoken by DECtalk     */
    LS4_MODE_DK_EMU,         /* &EC  DK'tronics allophones spoken by DECtalk*/
    LS4_MODE_AMDRUM,         /* &E3  write-driven 8-bit PCM at &FFxx        */
    LS4_MODE_LAMBDADRUM,     /* &FA-&FD, &C0, &C1: sample playback         */
    LS4_MODE_MIDI,           /* &D0 &42  the Ultimate MIDI Card           */
    LS4_MODE_DRUM_ARM,       /* &C0/&C1 sent, waiting for the voice count  */
    LS4_MODE_SERIAL,         /* &F1  UART passthrough -- and the MP3 path  */
    LS4_MODE_ECHO,           /* &C4  every byte to the LED bar / output port*/
    LS4_MODE_LED,            /* &F0  next byte goes to the LED bar          */
    LS4_MODE_DECTALK,        /* &EE  DECtalk text, inline commands and all  */
    LS4_MODE_EPSON           /* &EF  the simplified Epson control language  */
} ls4_mode_t;

/* The named control bytes. The rest -- getters, clock, sample store, and
   LambdaSpeak 3's bytes given back -- are case values in ls4_proto.c. */
#define LS4_CB_RESET      0xFF
#define LS4_CB_LED        0xF0   /* one byte to the LED bar                */
#define LS4_CB_ECHO       0xC4   /* echo-byte mode, from LambdaSpeak FS     */
#define LS4_CB_HANDSHAKE  0xC7   /* short getters: one command, one read    */
#define LS4_CB_AMDRUM     0xE3
#define LS4_CB_EPSON      0xEF
/*  LambdaSpeak 3's own bytes, which this card had given other meanings and
    gave back on 2026-11-05: &E8/&E9 confirmations off/on, &EA/&EB blocking
    speech on/off, &C3 speak the mode, &C5 the port echo test, &C6 "Daisy".
    Nearly every LambdaSpeak 3 program opens with &E8, and this card read it
    as "collect a line for the SP0256 rules" -- swallowing the mode byte after
    it, so The Wrath of the MCPC spoke DECtalk text as SP0256 allophones.

    What this card adds now lives behind &D0, which LambdaSpeak 3 never sends:
    &D0, LS4_X_..., argument. Slots are 0-7 and the flash disc library has
    bit 7, so &40-&7F were free. */
#define LS4_CB_EXT        0xD0
#define LS4_X_SPO         0x40   /* then text, CR: say it with the NRL rules */
#define LS4_X_GETSPO      0x41   /* then text, CR: hand the allophones back  */
/*  Ultimate MIDI Card emulation: every byte written to &FBEE goes straight
    out of the MIDI port at 31250 baud. Michael's BluePillCPC card decodes the
    same two addresses this one does, so software written for it -- TRACKER
    and the tablature composer -- can drive this card instead. */
#define LS4_X_MIDI        0x42
#define LS4_X_PLAYCITY    0x43   /* argument 0 off, 1 on, 2 silence          */
#define LS4_X_PC_STATUS   0x44   /* answered as a getter                     */
#define LS4_X_ACTLED      0x45   /* argument 0 off, else on: bus LEDs        */

#define LS4_CB_DECTALK    0xEE
#define LS4_CB_FLUSH      0xDE   /* speak what is buffered now */
#define LS4_CB_STOP       0xDF   /* asynchronous stop          */
#define LS4_CB_SERIAL     0xF1   /* UART passthrough, and the MP3 module   */
/* Inside serial mode &FF introduces a command of its own -- see
   ls4_serial_mode.h -- and &FF 20 is the way out. */
#define LS4_CB_SSA1_SP0   0xE2
#define LS4_CB_DK_SP0     0xE1
#define LS4_CB_SSA1_EMU   0xED
#define LS4_CB_DK_EMU     0xEC

/* LambdaDrum. &FA-&FD are LambdaSpeak 3's, one to four channels, with the
   legacy `speed` byte.

   The two new modes sit at &C0 and &C1, each followed by one byte giving the
   number of voices (1..8). &80-&BF is NOT free -- it is LambdaSpeak 3's
   parameter space: &8x flush delay, &9x speak rate, &Ax volume, &Bx voice.
   Of the whole control-byte range only &F6, &D0, &C4, &C1 and &C0 are
   unassigned, which is why the new modes take a parameter byte rather than
   a run of opcodes. */
#define LS4_CB_DRUM_LEGACY  0xFA   /* .. 0xFD, channels = b - 0xFA + 1   */
#define LS4_CB_DRUM_HZ      0xC0   /* + one byte: voices; rate is Hz/125 */
#define LS4_CB_DRUM_NOTE    0xC1   /* + one byte: voices; note+velocity  */

/* LambdaSpeak 3's parameter groups: the low nibble is the value, and 0 means
   "use the default". These are the reason &80-&BF is spoken for. */
#define LS4_CB_FLUSH_DELAY  0x80   /* &8x  delay = 10 + 10x ms           */
#define LS4_CB_SPEAK_RATE   0x90   /* &9x  rate  = 15 + 25x words/min    */
#define LS4_CB_VOLUME       0xA0   /* &Ax  14 levels, default 13         */
#define LS4_CB_VOICE        0xB0   /* &Bx  9 voices, default Perfect Paul*/

/*  Reported by &C9.
 *
 *  100, and deliberately not 40. LambdaSpeak 3's firmware reports 54 -- a
 *  revision counter, 54 revisions of it (lambdaspeak.c:100) -- while 40 was
 *  meant to read as "4.0", the generation. Two different schemes, and ours
 *  was the SMALLER number, so any program testing `version >= 54` rejected
 *  this card. 100 sits clear of anything that counter will reach and is
 *  obviously not an LS3 revision; |LSINFO prints "firmware 4.0" for people,
 *  so the byte does not have to carry the meaning as well. */
#define LS4_FIRMWARE_VERSION 100

/* &C2: play the card's synthesised chime. Weak in ls4_proto.c, so the host
   builds link; the firmware provides the real one in greet.c. */
void       ls4_pcm_test(void);
void       ls4_act_leds(int on);

void       ls4_proto_reset(void);
/* The CPC was reset (&F8FF): drop a half-sent command, upload, |SPO line or
   unread reply -- not MIDI, echo or serial mode (since c61e6ee), nor speech.
   Returns what it left, or NULL. */
const char *ls4_proto_cpc_reset(void);

/* Drives the flush timer for the buffered modes, which is how LambdaSpeak 3
   decides an utterance has ended: nothing new for a while, so speak what is
   held. Call it regularly with a free-running millisecond counter. */
void       ls4_proto_tick(uint32_t now_ms);

/* How much of the SP0256's own timing to impose on DECtalk in the &ED / &EC
   modes. Defaults to LS4_ALLO_TIMING_FULL. */
void       ls4_proto_set_allo_timing(ls4_allo_timing_t t);

/* Every DECtalk line the allophone modes build, for the console to print.
   Weak and empty by default. */
void       ls4_proto_trace_line(const char *line);

/* Drives the LambdaDrum sample clock: one mixed sample at the output rate.
   Returns 0 when nothing is playing. */
int16_t    ls4_proto_drum_sample(void);
void       ls4_proto_write(uint8_t b);   /* a CPC write to &FBEE            */
/*  The addresses the card answers reads on. &FAEE is the SSA-1's documented
    mirror of &FBEE, so the two are the same port; &FBFE is the DK'tronics
    one. They are named here because the protocol layer has to tell them
    apart: see ls4_proto_status_at(). */
#define LS4_ADDR_SSA1   0xFBEEu
#define LS4_ADDR_MIRROR 0xFAEEu
#define LS4_ADDR_DK     0xFBFEu

/*  What a CPC read of `addr` gives.

    Every mode but one answers all three ports alike, which is why this used
    to take no argument. MIDI mode does not: it imitates the Ultimate MIDI
    Card, where &FBFE says whether an incoming byte is waiting and &FBEE
    hands the byte over -- two different values, live at the same time. */
uint8_t    ls4_proto_status_at(uint16_t addr);
uint8_t    ls4_proto_status(void);       /* == ls4_proto_status_at(&FBEE)   */
/* The status byte for "an allophone was just written", for the bus write ISR
   to put straight into the read FIFOs -- the CPC can read 4 us after its OUT,
   which is inside one pass of the main loop. 0 means there is no such byte and
   the FIFOs must be left alone. */
int        ls4_proto_status_ald(uint8_t *busy, uint8_t *taken);
/*  1 while a write of &D2-&D9 to &FBEE would be one of LambdaSpeak 3's clock
    getters with the fast getters on (&E5/&E0): the bus interrupt answers it.
    The bus layer implements ls4_bus_fast_getter_taken(). */
int        ls4_proto_fast_getters(void);
int        ls4_bus_fast_getter_taken(void);

/* Called when the CPC has actually completed a read. The read cycle is what
   advances a getter or a download, rather than a timer -- see
   docs/read-triggered-handshake.md. */
void       ls4_proto_read_event_at(uint16_t addr);
void       ls4_proto_read_event(void);   /* == _at(&FBEE)                   */
int        ls4_proto_read_pending(void);
uint32_t   ls4_proto_getter_gen(void);   /* +1 per getter set up */
/* True in &C7 handshake mode, where the value is static until read. */
int        ls4_proto_handshake(void);

/*  A download's byte `ahead` places past the next one the CPC will read, or
    0 if the stream ends before that. Lets the bus layer keep the read FIFO
    full of a stream rather than one byte at a time, which is what stops a
    fast reader starving. */
int        ls4_proto_dl_peek(uint32_t ahead, uint8_t *out);

/*  The rest of a download as a contiguous run, for the bus layer to hand to
    a DMA channel. NULL/0 when no download is in flight. */
const uint8_t *ls4_proto_dl_ptr(void);
uint32_t       ls4_proto_dl_left(void);
/* Changes when a different stream starts, so the bus layer knows to throw
   away whatever the last one left queued. */
uint32_t       ls4_proto_dl_gen(void);
/* The bus layer saw the stream fully taken -- every byte handed to the
   reader -- while its count says some are left: read reports were lost. */
void           ls4_proto_dl_finish(void);
ls4_mode_t ls4_proto_mode(void);
uint8_t    ls4_proto_led(void);          /* last byte sent to the LED bar   */

/* A write to &FFxx while in Amdrum mode: one 8-bit PCM sample, straight
   through, exactly as the original's DAC saw it. Ignored in other modes. */
void       ls4_proto_amdrum(uint8_t sample);

/* Set by the protocol layer whenever the mode changes, so the caller can
   switch the audio path. Returns true if the sink must be write-driven. */
int        ls4_proto_wants_direct_audio(void);

/* Overridable by the platform: the firmware sends the line to DECtalk on core
   1, the host harness just records it. Returns 0 if the line was not taken. */
int        ls4_speak_line(const char *text);
void       ls4_speak_stop(void);
int        ls4_speak_idle(void);

#ifdef __cplusplus
}
#endif
#endif
