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

void    ls4_serialmode_enter(void);
void    ls4_serialmode_write(uint8_t b);
uint8_t ls4_serialmode_status(void);
void    ls4_serialmode_poll(void);      /* drain the UART into the buffer */
int     ls4_serialmode_left(void);      /* non-zero once &FF 20 has been seen */

/* Baud index 0..15; 6 is MIDI. Exposed so the mode announcement and the
   tests can name the rate. */
uint32_t ls4_serial_baud(uint8_t index);

/* When on, note-on messages arriving over MIDI play LambdaDrum samples
   without the CPC being involved at all. */
void ls4_midi_to_drum(int on);

#ifdef __cplusplus
}
#endif
#endif
