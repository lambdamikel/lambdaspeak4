/* SP0256-AL2 allophone -> DECtalk phoneme mapping. LambdaSpeak 4, GPL-3. */
#include "allophone_map.h"

#define V LS4_ALLO_VOWEL
#define C LS4_ALLO_CONS
#define P LS4_ALLO_PAUSE

/* Durations are the SP0256-AL2 datasheet figures in tenths of a millisecond.
   Where a mapping is not the obvious one, the reason is in the comment. */
const ls4_allophone_t ls4_allophones[64] = {
/* 00 */ { "PA1", "pause",    "_",   64, P },
/* 01 */ { "PA2", "pause",    "_",  256, P },
/* 02 */ { "PA3", "pause",    "_",  448, P },
/* 03 */ { "PA4", "pause",    "_",  960, P },
/* 04 */ { "PA5", "pause",    "_", 1984, P },
/* 05 */ { "OY",  "Boy",      "oy", 2912, V },
/* 06 */ { "AY",  "Sky",      "ay", 1729, V },
/* 07 */ { "EH",  "End",      "eh",  546, V },
/* 08 */ { "KK3", "Comb",     "k",   768, C },
/* 09 */ { "PP",  "Pow",      "p",  1472, C },
/* 0A */ { "JH",  "Dodge",    "jh",  984, C },
/* 0B */ { "NN1", "Thin",     "n",  1729, C },
/* 0C */ { "IH",  "Sit",      "ih",  455, V },
/* 0D */ { "TT2", "To",       "t",   960, C },
/* 0E */ { "RR1", "Rural",    "r",  1274, C },
/* 0F */ { "AX",  "Succeed",  "ax",  546, V },
/* 10 */ { "MM",  "Milk",     "m",  1820, C },
/* 11 */ { "TT1", "Part",     "t",   768, C },
/* 12 */ { "DH1", "They",     "dh", 1365, C },
/* 13 */ { "IY",  "See",      "iy", 1729, V },
/* 14 */ { "EY",  "Beige",    "ey", 2002, V },
/* 15 */ { "DD1", "Could",    "d",   455, C },
/* 16 */ { "UW1", "To",       "uw",  637, V },
/* 17 */ { "AO",  "Aught",    "ao",  728, V },
/* 18 */ { "AA",  "Hot",      "aa",  637, V },
/* 19 */ { "YY2", "Yes",      "yx", 1274, C },
/* 1A */ { "AE",  "Hat",      "ae",  819, V },
/* 1B */ { "HH1", "He",       "hx",  896, C },
/* 1C */ { "BB1", "Business", "b",   364, C },
/* 1D */ { "TH",  "Thin",     "th", 1280, C },
/* 1E */ { "UH",  "Book",     "uh",  728, V },
/* 1F */ { "UW2", "Food",     "uw", 1729, V },
         /* not "awt": the t of the example word "Out" is not part of the
            allophone, and DECtalk speaks it as a real /t/. */
/* 20 */ { "AW",  "Out",      "aw", 2548, V },
/* 21 */ { "DD2", "Do",       "d",   721, C },
/* 22 */ { "GG3", "Wig",      "g",  1105, C },
/* 23 */ { "VV",  "Vest",     "v",  1274, C },
/* 24 */ { "GG1", "Got",      "g",   721, C },
/* 25 */ { "SH",  "Ship",     "sh", 1984, C },
/* 26 */ { "ZH",  "Azure",    "zh", 1341, C },
         /* RR1 and RR2 are both the consonant /r/, differing in length.
            DECtalk's "rr" is the syllabic vowel of "bird" -- using it here
            put a whole extra syllable into words like "brain". */
/* 27 */ { "RR2", "Brain",    "r",   819, C },
/* 28 */ { "FF",  "Food",     "f",  1088, C },
/* 29 */ { "KK2", "Sky",      "k",  1344, C },
/* 2A */ { "KK1", "Can't",    "k",  1152, C },
/* 2B */ { "ZZ",  "Zoo",      "z",  1486, C },
         /* the velar nasal is "nx"; "n" loses it and "ng" is not a DECtalk
            symbol at all -- it parses as n followed by g. */
/* 2C */ { "NG",  "Anchor",   "nx", 2002, C },
/* 2D */ { "LL",  "Lake",     "ll",  819, C },
/* 2E */ { "WW",  "Wool",     "w",  1456, C },
         /* XR is the /air/ of "repair", which is DECtalk "er"; "ar" is the
            /ar/ of "alarm" and belongs to 3B. DECtalk's own letter-to-sound
            rules render "repair" as ey + r, and "er" is bit-identical to
            that -- the single symbol is used because a single duration then
            covers the whole r-coloured vowel, as it does on the SP0256. */
/* 2F */ { "XR",  "Repair",   "er", 2457, V },
         /* DECtalk has no voiceless w; the aspiration is dropped rather than
            spelled as hx + w, which comes out as a separate /h/. */
/* 30 */ { "WH",  "Whig",     "w",  1452, C },
/* 31 */ { "YY1", "Yes",      "yx",  910, C },
/* 32 */ { "CH",  "Church",   "ch", 1472, C },
         /* ER1 and ER2 are the unstressed and stressed /er/ of "letter" and
            "fir" -- DECtalk "rr". They differ only in length, which is now
            carried, so both map to the same symbol. */
/* 33 */ { "ER1", "Letter",   "rr", 1092, V },
/* 34 */ { "ER2", "Fir",      "rr", 2093, V },
/* 35 */ { "OW",  "Beau",     "ow", 1729, V },
         /* The one entry that does not follow its example word: DECtalk says
            "bath" with a voiceless th, but DH1 and DH2 are a positional pair
            like KK1/KK2/KK3 and NN1/NN2, so both are the voiced sound. The
            voiceless one is TH at 0x1D. Printings of the datasheet that give
            the example as "bathe" are the consistent ones. */
/* 36 */ { "DH2", "Bathe",    "dh", 1820, C },
/* 37 */ { "SS",  "Vest",     "s",   640, C },
/* 38 */ { "NN2", "No",       "n",  1365, C },
/* 39 */ { "HH2", "Hoe",      "hx", 1260, C },
/* 3A */ { "OR",  "Store",    "or", 2366, V },
/* 3B */ { "AR",  "Alarm",    "ar", 2002, V },
         /* YR is the /ear/ of "clear", DECtalk "ir". The old "ehr" is just
            an alias for "er", so clear rhymed with care. */
/* 3C */ { "YR",  "Clear",    "ir", 2457, V },
/* 3D */ { "GG2", "Guest",    "g",   694, C },
/* 3E */ { "EL",  "Saddle",   "el", 1365, V },
/* 3F */ { "BB2", "Business", "b",   502, C },
};

#undef V
#undef C
#undef P

/* A DECtalk vowel carries roughly this much onset glide on top of whatever
   duration is asked for; measured across the vowel inventory against the
   core itself. Subtracted in FULL timing where there is room for it. */
#define LS4_VOWEL_ONSET_MS 66
#define LS4_MIN_FORCED_MS  30

/* Pauses at or above this length are the ones SP0256 programs use between
   words rather than as stop closures, so they also get a word boundary --
   without one, DECtalk runs the whole utterance together as a single word. */
#define LS4_WORD_PAUSE_TMS 900

/* Minimal appender: tracks the length the body would have had even after
   the buffer fills, so the caller can detect truncation. */
typedef struct { char *p; size_t cap, len; } ls4_sb_t;

static void sb_putc(ls4_sb_t *s, char c) {
    if (s->len + 1 < s->cap) s->p[s->len] = c;
    s->len++;
}

static void sb_puts(ls4_sb_t *s, const char *t) {
    while (*t) sb_putc(s, *t++);
}

static void sb_putu(ls4_sb_t *s, unsigned v) {
    char tmp[8];
    int  i = 0;
    do { tmp[i++] = (char)('0' + v % 10u); v /= 10u; } while (v && i < (int)sizeof tmp);
    while (i--) sb_putc(s, tmp[i]);
}

static void sb_putdur(ls4_sb_t *s, unsigned ms) {
    sb_putc(s, '<');
    sb_putu(s, ms);
    sb_putc(s, '>');
}

size_t ls4_allo_to_dectalk(const uint8_t *allo, size_t n,
                           char *out, size_t cap,
                           ls4_allo_timing_t timing) {
    ls4_sb_t s;
    size_t   i;

    s.p = out; s.cap = cap; s.len = 0;

    for (i = 0; i < n; i++) {
        const ls4_allophone_t *a;
        unsigned ms;

        if (allo[i] > 0x3F) continue;      /* not an allophone code */
        a  = &ls4_allophones[allo[i]];
        ms = (unsigned)((a->tms + 5) / 10);

        if (a->cls == LS4_ALLO_PAUSE) {
            /*  NONE is LambdaSpeak 3, exactly: every pause is a single
             *  space and nothing else.
             *
             *  LS3's loop is three lines and worth quoting, because it is
             *  the reference that sounds right:
             *
             *      if (byte < 5)  emit " ";
             *      else         { emit allo; emit " "; }
             *
             *  No `_`, no durations, a space after everything. Emitting
             *  `_<198>` instead gives DECtalk a phrase boundary, and it
             *  applies a terminal falling contour to it -- the "downer"
             *  voice Mike heard, where LS3 stayed monotone. A real SP0256
             *  has no intonation at all: measured 108.9 Hz, flat. */
            if (timing == LS4_ALLO_TIMING_NONE) {
                sb_putc(&s, ' ');
                continue;
            }
            {
                /*  The trailing space is not optional. Without it a short
                 *  pause runs straight into the phoneme after it --
                 *  `m<182> _<45>s<64>` -- and DECtalk reports a command
                 *  error in the phoneme and gives up on the rest.
                 *
                 *  That is the `m _ s` of "jim|soft": AMSOFT and JIMSOFT
                 *  are each two allophone groups with a PA3 between, so the
                 *  very first thing Roland in Space says lands on it. The
                 *  separator went onto the phoneme branch when the
                 *  concatenation bug was fixed and this branch was missed,
                 *  because it `continue`s before reaching it. */
                const int word = a->tms >= LS4_WORD_PAUSE_TMS;
                if (word) sb_putc(&s, ' ');
                sb_putc(&s, '_');
                sb_putdur(&s, ms);
                sb_putc(&s, ' ');
            }
            continue;
        }

        /*  Every phoneme is separated, as LambdaSpeak 3 separated them.
         *
         *  This file used to concatenate them, on the reasoning that making
         *  each allophone its own token suppresses coarticulation and
         *  stretches the utterance by about a fifth. Both of those are true
         *  and neither matters, because concatenation is ambiguous to
         *  DECtalk's phoneme parser and it does not fail safely: given
         *  ROLAND as `rowllaend` it speaks "err" and discards the rest of
         *  the word. Mike heard exactly that on the card, and that LS3
         *  sounded better here -- which it did, for this reason.
         *
         *  A stretched word is a cosmetic cost. A truncated one is wrong.
         *  FULL timing happened to be safe already, since the durations
         *  separate the phonemes -- and FULL is now the default -- but the
         *  correctness of the output should not depend on a timing choice. */
        sb_puts(&s, a->dec);

        if (timing == LS4_ALLO_TIMING_FULL) {
            if (a->cls == LS4_ALLO_VOWEL &&
                ms > LS4_VOWEL_ONSET_MS + LS4_MIN_FORCED_MS)
                ms -= LS4_VOWEL_ONSET_MS;
            if (ms < LS4_MIN_FORCED_MS) ms = LS4_MIN_FORCED_MS;
            sb_putdur(&s, ms);
        }
        sb_putc(&s, ' ');
    }

    if (cap) s.p[s.len < cap ? s.len : cap - 1] = '\0';
    return s.len;
}
