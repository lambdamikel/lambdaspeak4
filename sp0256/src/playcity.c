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

/*  The port defines live in playcity.h: the ISR's filter needs them too. */

void playcity_reset(playcity_t *pc, uint32_t out_hz)
{
    memset(pc, 0, sizeof *pc);
    /*  2 MHz, because that is what the hardware powers up at and no clock
     *  index can select it again -- a reset is the only way back. */
    psg_reset(&pc->left,  2000000u, out_hz);
    psg_reset(&pc->right, 2000000u, out_hz);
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
            /*  &F880 is a Z80 CTC channel-0 register, not a magic port, so
             *  the CTC's own rule decides what a byte means: bit 0 set makes
             *  it a CONTROL word, and bit 2 set within that control word says
             *  the NEXT byte written here is the channel's time constant --
             *  which on PlayCity is the PSG clock divider. Bit 0 clear is an
             *  interrupt vector and must not arm anything.
             *
             *  This used to arm on the literal byte $7F, because $7F is what
             *  Arkos's example writes. ReSeT #10 -- the PlayCity music disc,
             *  from the card's own author -- writes **$77**: the same control
             *  word without CLK_TRIGGER. Matching the byte instead of the rule
             *  dropped its clock programming on the floor and played the whole
             *  disc at the power-up clock, an octave out, with nothing to show
             *  for it. Match the rule. */
            if (pc->ctc_armed) {
                pc->ctc_armed  = 0;
                pc->constant   = data;
                pc->clock_set  = 1;
                psg_set_clock(&pc->left,  psg_clock_for_index(data));
                psg_set_clock(&pc->right, psg_clock_for_index(data));
                pc->touched = 1;
            } else if ((data & 0x05u) == 0x05u) {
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

int16_t LS4_HOT(playcity_sample)(playcity_t *pc)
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

/*  On by default: a card that has to be switched on before a PlayCity tune
 *  plays would fail silently for anyone who did not know to do it, which is
 *  the worse failure. The switch exists for the other direction -- &F8xx is
 *  the CPC's general expansion range, so if a real PlayCity or anything else
 *  that uses those ports is in the chain, this one has to be told to let go.
 */
static uint8_t enabled = 1;

void playcity_enable(int on) { enabled = (uint8_t)(on ? 1 : 0); }

/*  What |PCINFO prints, in one byte: bit 0 enabled, bit 1 something has
 *  written a register, high nibble the clock index (0xF = never set, so
 *  still at the 2 MHz power-up clock). */
uint8_t playcity_status(void)
{
    /*  0xF means "never programmed", which is why `clock_set` exists rather
     *  than a sentinel in the constant itself: a tune is free to write a
     *  time constant of 15 and the display must not call that power-up. */
    const uint8_t idx = (uint8_t)(the_card.clock_set
                                  ? (the_card.constant & 0x0Fu) : 0x0Fu);
    return (uint8_t)((enabled ? 1u : 0u)
                   | (the_card.touched ? 2u : 0u)
                   | (uint8_t)(idx << 4));
}

void playcity_init(uint32_t out_hz) { playcity_reset(&the_card, out_hz); }

int playcity_bus_write(uint16_t addr, uint8_t data)
{
    if (!enabled) return 0;         /* let the address fall through */
    return playcity_write(&the_card, addr, data);
}

/*  A chip with all three amplitude registers at zero cannot make a sound:
 *  vol[0] is 0, and a channel following the envelope has bit 4 set in its
 *  amplitude register, so this is exact rather than an approximation.
 *
 *  It matters because `touched` alone is too generous. |PCCLOCK writes the
 *  CTC and nothing else, which marks the card used and made the mixer render
 *  six silent channels for the rest of the session -- PCDTALK.BAS sets the
 *  clock in its header, so every run paid the full cost before a note was
 *  asked for. */
static inline int psg_silent(const psg_t *p)
{
    return !(p->reg[8] | p->reg[9] | p->reg[10]);
}

/*  Is PlayCity actually contributing to this sample? The mixer asks because
 *  rendering six channels changes how long a fill chunk takes, and that time
 *  is bus latency as well as audio. */
int LS4_HOT(playcity_mix_active)(void)
{
    return enabled && playcity_active(&the_card)
        && !(psg_silent(&the_card.left) && psg_silent(&the_card.right));
}

int16_t LS4_HOT(playcity_mix)(void)
{
    return playcity_mix_active() ? playcity_sample(&the_card) : 0;
}

/*  Silence without forgetting the clock -- what |PCOFF wants. A full reset
 *  would put it back to 2 MHz and a tune would restart a key out. */
void playcity_silence(void)
{
    unsigned i;
    for (i = 0; i < 2; i++) {
        psg_t *p = i ? &the_card.right : &the_card.left;
        psg_select(p, 7); psg_write(p, 0x3Fu);      /* all sources off  */
        psg_select(p, 8); psg_write(p, 0);          /* and no amplitude */
        psg_select(p, 9); psg_write(p, 0);
        psg_select(p, 10); psg_write(p, 0);
    }
}
