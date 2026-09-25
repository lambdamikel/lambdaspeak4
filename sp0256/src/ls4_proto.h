/* LambdaSpeak control-byte protocol, as seen at CPC I/O port &FBEE / &FBFE.
   LambdaSpeak 4, GPL-3.

   Bytes the CPC writes are either content (< 128) or control bytes (>= 128),
   which is LambdaSpeak 3's dispatcher convention. This layer is deliberately
   free of any hardware dependency so it can be exercised on a PC -- see
   host/cpc_stream.c -- before a CPC is anywhere near it. */
#ifndef LS4_PROTO_H
#define LS4_PROTO_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    LS4_MODE_SSA1_SP0 = 0,   /* &E2  authentic SSA-1, SP0256 emulation      */
    LS4_MODE_DK_SP0,         /* &E1  authentic DK'tronics, SP0256 emulation */
    LS4_MODE_AMDRUM,         /* &E3  stage 3, not implemented yet           */
    LS4_MODE_LED             /* &F0  next byte goes to the LED bar          */
} ls4_mode_t;

/* Control bytes implemented so far. The full LambdaSpeak 3 table is larger;
   the rest arrive with DECtalk (stage 4) and Amdrum (stage 3). */
#define LS4_CB_RESET      0xFF
#define LS4_CB_LED        0xF0
#define LS4_CB_AMDRUM     0xE3
#define LS4_CB_SSA1_SP0   0xE2
#define LS4_CB_DK_SP0     0xE1

void       ls4_proto_reset(void);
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

#ifdef __cplusplus
}
#endif
#endif
