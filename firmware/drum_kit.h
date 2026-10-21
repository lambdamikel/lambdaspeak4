/* A kit synthesised on the card, for stage 5 bring-up.  LambdaSpeak 4, GPL-3. */
#ifndef LS4_DRUM_KIT_H
#define LS4_DRUM_KIT_H
void drum_kit_build(void);        /* generate the kit into the flash store */
void drum_kit_play(int which);    /* 0 = a beat, 1 = a scale in note mode  */
void drum_kit_timecheck(void);    /* time one note against its own length  */
void drum_kit_receive(void);      /* take a kit over USB: KIT...      */
void drum_kit_hit(unsigned i);    /* audition one table entry         */
void drum_kit_tick(void);         /* call from the main loop               */
#endif
