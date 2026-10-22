/* LambdaSpeak 3's serial mode (&F1), which is a richer thing than a byte
   pipe -- and which is also how both the MP3 module and MIDI work.
   LambdaSpeak 4, GPL-3.

   Inside the mode, &FF introduces a command; &FF &FF sends a literal 255.
   Bytes from the CPC either go straight out (direct mode) or accumulate
   until flushed (buffered mode, the default). Received bytes land in a
   buffer the CPC walks with a read cursor.

   MIDI needs no commands of its own: baud index 6 is 31250, and the monitor
   sub-modes (&FF 10 for in, &FF 50 for in and out) are what LambdaSpeak 3
   documents as "realtime MIDI". The only new part here is that incoming
   notes can play LambdaDrum samples directly. */
#ifndef LS4_SERIAL_MODE_H
#define LS4_SERIAL_MODE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* 256 + 268, as LambdaSpeak 3 sizes it, and it overflows by design. */
#define LS4_SER_BUF 524

/*  The READY byte the listener loop shows: 16, not the 32 of the native
    modes. LambdaSpeak 3's own README says both -- 32 in the prose under
    "Serial Mode", 16 in the table of ready indicators and in the sentence
    about the listener loop. The demos settle it: MIDI.BAS, MIDIOUT.BAS and
    MIDISYN.BAS on LS300.DSK all say

        WAIT &FBEE,16

    after every command byte, and WAIT waits for a bit to be *set*, so a card
    answering 32 never satisfies it -- 32 AND 16 is 0 and the program hangs
    forever. MIDIMON.BAS's assembler says `cp 16` outright. This card
    returned 32 until that was checked. */
#define LS4_SER_READY 16

void    ls4_serialmode_enter(void);
void    ls4_serialmode_write(uint8_t b);
uint8_t ls4_serialmode_status(void);
void    ls4_serialmode_poll(void);      /* drain the UART into the buffer */
int     ls4_serialmode_left(void);      /* non-zero once &FF 20 has been seen */

/*  A reply inside serial mode is a sequence -- the value, then 0, then READY
    -- and like every other sequence on this card it is the CPC's read that
    advances it, not a delay here. It used to be advanced by the status call
    itself, which meant the main loop walked the whole sequence in two passes
    whether the CPC had read anything or not: about 9 us for a value LS3 holds
    for 20 ms on slow getters. Nothing the CPC did could reliably catch it. */
void    ls4_serialmode_read_event(void);
int     ls4_serialmode_read_pending(void);

/* Baud index 0..15; 6 is MIDI. Exposed so the mode announcement and the
   tests can name the rate. */
uint32_t ls4_serial_baud(uint8_t index);

/* When on, note-on messages arriving over MIDI play LambdaDrum samples
   without the CPC being involved at all. */
void ls4_midi_to_drum(int on);

/*  Pulses the LED level meter from MIDI note velocities, in either
    direction. The MIDI modes put no audio through the card, so the meter --
    which the mixer feeds -- would otherwise stay dark for a whole song.
    `incoming` picks which stream's running status to use. */
void ls4_midi_meter(uint8_t b, int incoming);

#ifdef __cplusplus
}
#endif
#endif
