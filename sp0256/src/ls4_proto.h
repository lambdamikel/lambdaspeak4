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
    LS4_MODE_LAMBDADRUM,     /* &FA-&FD, &B0-&B3, &B8: sample playback      */
    LS4_MODE_LED,            /* &F0  next byte goes to the LED bar          */
    LS4_MODE_DECTALK,        /* &EE  DECtalk text, inline commands and all  */
    LS4_MODE_EPSON           /* &EF  the simplified Epson control language  */
} ls4_mode_t;

/* Control bytes implemented so far. The full LambdaSpeak 3 table is larger;
   the clock, serial and EEPROM groups are still missing. */
#define LS4_CB_RESET      0xFF
#define LS4_CB_LED        0xF0
#define LS4_CB_AMDRUM     0xE3
#define LS4_CB_EPSON      0xEF
#define LS4_CB_DECTALK    0xEE
#define LS4_CB_FLUSH      0xDE   /* speak what is buffered now */
#define LS4_CB_STOP       0xDF   /* asynchronous stop          */
#define LS4_CB_SSA1_SP0   0xE2
#define LS4_CB_DK_SP0     0xE1
#define LS4_CB_SSA1_EMU   0xED
#define LS4_CB_DK_EMU     0xEC

/* LambdaDrum. &FA-&FD are LambdaSpeak 3's, one to four channels, with the
   legacy `speed` byte. &B0-&B3 are the same but the fourth byte is Hz/125,
   and &B8 is note mode against the sample table. &80-&BF is almost entirely
   unused in LambdaSpeak 3, which is why the new ones live there. */
#define LS4_CB_DRUM_LEGACY  0xFA   /* .. 0xFD, channels = b - 0xFA + 1 */
#define LS4_CB_DRUM_HZ      0xB0   /* .. 0xB3, channels = b - 0xB0 + 1 */
#define LS4_CB_DRUM_NOTE    0xB8   /* eight voices, note + velocity    */

void       ls4_proto_reset(void);

/* Drives the flush timer for the buffered modes, which is how LambdaSpeak 3
   decides an utterance has ended: nothing new for a while, so speak what is
   held. Call it regularly with a free-running millisecond counter. */
void       ls4_proto_tick(uint32_t now_ms);

/* How much of the SP0256's own timing to impose on DECtalk in the &ED / &EC
   modes. Defaults to LS4_ALLO_TIMING_PAUSES. */
void       ls4_proto_set_allo_timing(ls4_allo_timing_t t);

/* Drives the LambdaDrum sample clock: one mixed sample at the output rate.
   Returns 0 when nothing is playing. */
int16_t    ls4_proto_drum_sample(void);
void       ls4_proto_write(uint8_t b);   /* a CPC write to &FBEE            */
uint8_t    ls4_proto_status(void);       /* what a CPC read of &FBEE gives  */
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
