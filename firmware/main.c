/* LambdaSpeak 4 firmware.  GPL-3.
 *
 * Core 0 watches the CPC bus and dispatches control bytes; core 1 runs DECtalk.
 * SP0256 and Amdrum audio go out on their own PWM pin, DECtalk on its own --
 * summed in the analogue domain for now, as LambdaSpeak 3 does. Merging them
 * into one digital mixer is the next step.
 */
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "sp0256_speak.h"
#include "sp0256_rom.h"
#include "audio_pwm.h"
#include "ls4_proto.h"
#include "cpc_bus.h"
#include "dectalk_speak.h"

#ifndef SP0256_AUDIO_GPIO
#define SP0256_AUDIO_GPIO 16
#endif

/* Platform bindings for the protocol layer's weak hooks. */
int  ls4_speak_line(const char *text) { return dectalk_say(text) ? 1 : 0; }
void ls4_speak_stop(void)             { dectalk_stop(); }
int  ls4_speak_idle(void)             { return dectalk_idle() ? 1 : 0; }

int main(void)
{
    /* pico_audio_pwm's PIO program assumes a 48 MHz PIO clock, so the core has
       to run at 96 MHz for DECtalk's output to play at the right pitch. The
       SP0256 path derives its DMA pacing from clk_sys and follows along. */
    set_sys_clock_khz(96000, false);

    stdio_init_all();
    ls4_proto_reset();
    audio_pwm_init(SP0256_AUDIO_GPIO, SP0256_SAMPLE_RATE);
    cpc_bus_init();
    dectalk_init();

    printf("LambdaSpeak 4: SP0256 + Amdrum + DECtalk, %u MHz\n",
           (unsigned)(clock_get_hz(clk_sys) / 1000000));

    for (;;) {
        cpc_bus_poll();
        audio_pwm_direct(ls4_proto_wants_direct_audio());
        if (audio_pwm_needs_fill()) audio_pwm_fill(sp0256_speak_next_sample);
    }
}
