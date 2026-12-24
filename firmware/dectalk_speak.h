/* DECtalk, running on core 1. LambdaSpeak 4, GPL-3. */
#ifndef DECTALK_SPEAK_H
#define DECTALK_SPEAK_H
#include <stdbool.h>

void dectalk_init(void);                 /* launches core 1 and waits for it */
bool dectalk_say(const char *text);      /* queue a line; false if the queue is full */
void dectalk_stop(void);                 /* abandon what is being spoken      */
bool dectalk_idle(void);                 /* nothing queued and nothing speaking */
unsigned dectalk_queued(void);
/* How deep core 1's stack has been, and how deep it can go before the heap. */
void dectalk_stack(unsigned *used, unsigned *room);           /* lines still waiting, excluding the
                                            one being spoken                   */
#endif
