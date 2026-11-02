/*  PlayCity, in firmware.  LambdaSpeak 4, GPL-3.  See playcity.h.
 *
 *  The port map, from docs/playcity.md:
 *
 *      &F8FF   soft reset -- both PSGs, and the clock back to 2 MHz
 *      &F880   CTC channel 0: $7F selects the clock generator, then an index
 *      &F988   left  PSG -- select register      &F888   left  -- write
 *      &F984   right PSG -- select register      &F884   right -- write
 *
 *  Note how select and write relate: **same low byte, high byte one apart**,
 *  which is not decoration. Arkos exploits it directly --
 *
 *      ld bc,#F988 : out (c),h : dec b : out (c),l
 *
 *  -- so the decode has to treat &F9xx and &F8xx as the same device seen
 *  through two addresses, rather than as two unrelated ports.
 */
#include <string.h>
#include "playcity.h"

#define PC_RESET   0xF8FFu
#define PC_CTC0    0xF880u
#define PC_L_SEL   0xF988u
#define PC_L_WR    0xF888u
#define PC_R_SEL   0xF984u
#define PC_R_WR    0xF884u

void playcity_reset(playcity_t *pc, uint32_t out_hz)
{
    memset(pc, 0, sizeof *pc);
    /*  2 MHz, because that is what the hardware powers up at and no clock
     *  index can select it again -- a reset is the only way back. */
    psg_reset(&pc->left,  2000000u, out_hz);
    psg_reset(&pc->right, 2000000u, out_hz);
    pc->clock_index = 0xFFu;
}

int playcity_write(playcity_t *pc, uint16_t addr, uint8_t data)
{
    switch (addr) {
        case PC_RESET:
            /*  A soft reset keeps the output rate but takes everything else
             *  back to power-up, clock included. Note this port is also the
             *  CPC's own generic peripheral reset -- AMSDOS writes it once
             *  at boot -- so hitting it is normal and not a sign of
             *  PlayCity software. That is why it does not set `touched`. */
            {
                const uint32_t rate = pc->left.out_hz;
                playcity_reset(pc, rate);
            }
            return 1;

        case PC_CTC0:
            /*  $7F selects the clock generator; the byte after it is the
             *  index. Arkos writes exactly this pair and nothing else. */
            if (pc->ctc_armed) {
                pc->ctc_armed   = 0;
                pc->clock_index = (uint8_t)(data & 0x0Fu);
                psg_set_clock(&pc->left,  psg_clock_for_index(pc->clock_index));
                psg_set_clock(&pc->right, psg_clock_for_index(pc->clock_index));
                pc->touched = 1;
            } else if (data == 0x7Fu) {
                pc->ctc_armed = 1;
            }
            return 1;

        case PC_L_SEL: psg_select(&pc->left,  data); pc->touched = 1; return 1;
        case PC_L_WR:  psg_write (&pc->left,  data); pc->touched = 1; return 1;
        case PC_R_SEL: psg_select(&pc->right, data); pc->touched = 1; return 1;
        case PC_R_WR:  psg_write (&pc->right, data); pc->touched = 1; return 1;

        default:
            return 0;
    }
}

int16_t playcity_sample(playcity_t *pc)
{
    /*  One audio path on this card, so the two PSGs sum to mono. Halved
     *  because six channels at full amplitude would otherwise swamp
     *  everything else in the mixer -- and PlayCity is meant to play
     *  *beside* the CPC's own AY, not over it. */
    const int32_t l = psg_sample(&pc->left);
    const int32_t r = psg_sample(&pc->right);
    return (int16_t)((l + r) / 2);
}

/*  ---------------------------------------------------------------------
 *  The one card the firmware has, and the two hooks it is reached through.
 *  Kept here rather than in cpc_bus.c so the host tests can drive the same
 *  code without pulling in the bus.  */
static playcity_t the_card;

void playcity_init(uint32_t out_hz) { playcity_reset(&the_card, out_hz); }

int playcity_bus_write(uint16_t addr, uint8_t data)
{
    return playcity_write(&the_card, addr, data);
}

/*  Zero, and cheaply, until something has actually written a register. Six
 *  channels rendered per sample is not free, and a CPC that has never heard
 *  of PlayCity should not pay for it. */
int16_t playcity_mix(void)
{
    return playcity_active(&the_card) ? playcity_sample(&the_card) : 0;
}
