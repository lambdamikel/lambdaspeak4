/* Boot announcement: DECtalk, then the SP0256-AL2 voice, then a gong.  GPL-3 */
#ifndef GREET_H
#define GREET_H
void greet_start(void);   /* arms it; nothing is spoken from here */
void greet_tick(void);    /* call from the main loop until greet_busy() is 0 */
int  greet_busy(void);
void greet_abort(void);   /* before anything that writes flash */
void greet_chime(void);  /* the chime alone -- |PCMTEST, &C2 */
/*  The PlayCity ready flourish on its own, for the console's 'C'. */
void greet_playcity(void);

#endif
