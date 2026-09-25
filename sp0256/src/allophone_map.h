/* SP0256-AL2 allophone -> DECtalk phoneme mapping.
   LambdaSpeak 4, GPL-3.

   Used by the &ED / &EC emulation modes, where an SSA-1 or DK'tronics
   allophone stream is spoken in the DECtalk voice instead of through the
   SP0256 emulation. The authentic modes (&E2 / &E1) do not come through
   here at all -- they go to sp0256_speak.c.

   The DECtalk symbols below are the US ARPAbet set that DECtalk actually
   accepts (usa_arpa[] in the core). Three traps are worth knowing, because
   LambdaSpeak 3's table fell into all of them: there is no "ng" (the velar
   nasal is "nx", and "ng" silently parses as n + g), there is no "aw t"
   digraph (a trailing t is a real /t/), and "ehr" is simply an alias for
   "er" rather than eh + r. Anything unmatched is degraded silently, never
   flagged, which is why the table was checked symbol by symbol against the
   core's own table and against rendered audio. */
#ifndef LS4_ALLOPHONE_MAP_H
#define LS4_ALLOPHONE_MAP_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* Duration class, which decides word-boundary and onset-compensation
   treatment. "Vowel" here means vowel-like in DECtalk's timing, so the
   syllabic el and rr are in it too. */
enum { LS4_ALLO_PAUSE = 0, LS4_ALLO_VOWEL, LS4_ALLO_CONS };

typedef struct {
    const char *name;   /* SP0256-AL2 mnemonic, e.g. "NG"            */
    const char *word;   /* the datasheet's example word              */
    const char *dec;    /* DECtalk US ARPAbet symbol, lower case     */
    uint16_t    tms;    /* native duration, tenths of a millisecond  */
    uint8_t     cls;    /* LS4_ALLO_*                                */
} ls4_allophone_t;

extern const ls4_allophone_t ls4_allophones[64];

typedef enum {
    LS4_ALLO_TIMING_NONE = 0, /* let DECtalk choose every duration        */
    LS4_ALLO_TIMING_PAUSES,   /* keep the stream's pauses, free the rest  */
    LS4_ALLO_TIMING_FULL      /* hold every allophone to its native length*/
} ls4_allo_timing_t;

/* Convert n allophone codes into a DECtalk phoneme body -- the part that
   goes between the brackets, so the caller still supplies
   "[:phone arpa speak on][" and "]". Codes above 0x3F are skipped.

   Always NUL-terminates when cap > 0. Returns the length the body would
   have had, so a return >= cap means the output was truncated. */
size_t ls4_allo_to_dectalk(const uint8_t *allo, size_t n,
                           char *out, size_t cap,
                           ls4_allo_timing_t timing);

#ifdef __cplusplus
}
#endif
#endif
