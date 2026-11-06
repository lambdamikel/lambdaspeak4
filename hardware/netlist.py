#!/usr/bin/env python3
"""The single authoritative netlist for LambdaSpeak 4.

Generated rather than typed, for the same reason the connector table in
docs/board.md is: thirty bus signals through three buffers is a lot of
transcription, and a wrong pin number produces a netlist that looks right.

Emits JSON for the schematic generator, a readable table for review, and is
the reference a KiCad netlist export gets diffed against.
"""
import json, sys
from collections import defaultdict

# --- the CPC expansion connector, odd 1..49 / even 2..50 -------------------
ODD  = ["SOUND","A15","A13","A11","A9","A7","A5","A3","A1","D7","D5","D3","D1",
        "VCC","/M1","nIORQ","nWR","/INT","/BUSRQ","READY","nRSET","ROMDIS",
        "RAMDIS","LPEN","GND"]
EVEN = ["GND","A14","A12","A10","A8","A6","A4","A2","A0","D6","D4","D2","D0",
        "/MREQ","/RFSH","nRD","/HALT","/NMI","/BUSAK","nBRST","nROMEN","/RAMRD",
        "CURSOR","/EXP","CLK4"]
J1 = {}
for i in range(25):
    J1[2*i+1] = ODD[i]
    J1[2*i+2] = EVEN[i]

# --- 74LVC245, SOIC-20 -----------------------------------------------------
#   1 DIR | 2..9 A0..A7 | 10 GND | 11..18 B7..B0 | 19 /OE | 20 VCC
#
# Verified against KiCad's own 74LS245 symbol, which 74HC245 extends: pin 1
# is "A->B", pin 19 is "CE", and the A and B sides are numbered from 0. The
# LVC part shares the pinout, so the symbol is 74LS245 with the value field
# set to 74LVC245.
def lvc245(ref, pairs, dir_net, oe="GND"):
    """pairs: list of (A-side net, B-side net) for bits 1..8, low bit first."""
    n = []
    n.append((f"{ref}.1", dir_net))
    n.append((f"{ref}.19", oe))
    n.append((f"{ref}.10", "GND"))
    n.append((f"{ref}.20", "+3V3"))
    for bit, (a, b) in enumerate(pairs):          # bit 0 -> A1/B1
        if a: n.append((f"{ref}.{2 + bit}", a))   # A1 = pin 2
        if b: n.append((f"{ref}.{18 - bit}", b))  # B1 = pin 18
    return n

nets = []

# U1  data bus, bidirectional, DIR from GP27
# U1's A side stops at D0_BUF..D7_BUF; R27-R34 carry it the rest of the way
# to the connector. The reason is in board.md's routing checklist: the data
# buffer's direction pin and the RP2350's own pin directions change on
# adjacent PIO instructions, so for about 7 ns the buffer is enabled towards
# the CPC while the chip's pins are still inputs. 100 ohms bounds a 5 V
# contention to 50 mA, and against the bus's ~100 pF it costs 10 ns of edge
# -- one percent of a 1 us CPC cycle.
nets += lvc245("U1", [(f"D{i}_BUF", f"GP{i}") for i in range(8)], "GP27")
# R37 holds DIR high -- the buffer facing the card, not the CPC -- from
# power-on until cpc_bus_init() drives GP27. The RP2350 brings its pads up
# with the pull-down on, so without this the card drives the Z80's data bus
# for as long as the boot ROM takes. Board 1 has shown no symptom (R27-R34
# bound the contention), so this is hygiene, not a fix: docs/rev2.md.
nets += [("R37.1", "GP27"), ("R37.2", "+3V3")]
for i in range(8):
    nets += [(f"R{27+i}.1", f"D{i}_BUF"), (f"R{27+i}.2", f"D{i}")]
# U2  A0-A7, U3  A8-A15, both CPC -> chip, so DIR tied for A->B
nets += lvc245("U2", [(f"A{i}",  f"GP{8+i}")  for i in range(8)], "+3V3")
nets += lvc245("U3", [(f"A{8+i}", f"GP{16+i}") for i in range(8)], "+3V3")
# U4  control in: five of eight; unused inputs tied, not left floating
nets += lvc245("U4", [("nIORQ","GP24"), ("nRD","GP25"), ("nWR","GP26"),
                      ("nROMEN","GP28"), ("nRSET","GP46"),
                      ("GND",None), ("GND",None), ("GND",None)], "+3V3")

# --- 74LVC32 quad OR, SOIC-14: ROMDIS buffer on gate 1 ---------------------
#   1,2 in / 3 out | 4,5 in / 6 out | 7 GND | 8 out / 9,10 in | 11 out / 12,13 in | 14 VCC
# D6 lets U5 pull ROMDIS high and never low. U5 is push-pull, so wired
# straight to the connector it held the shared line low whenever the card
# was powered, and no other ROM card could assert it: a DDI-3 lost Parados
# on 2026-10-16. Board 1 carries this diode as a bodge across a cut trace.
# Anode on U5, cathode toward J1 pin 43; R3 sets the idle level, and other
# ROM cards now OR in. A Schottky: ~3.05 V high against the CPC's 2.0 V
# V_IH, where a 1N4148 leaves 2.70. docs/rev2.md, docs/board.md.
nets += [("U5.1","GP29"), ("U5.2","GND"), ("U5.3","ROMDIS_DRV"),
         ("U5.7","GND"), ("U5.14","+3V3"),
         ("D6.A","ROMDIS_DRV"), ("D6.K","ROMDIS_OUT")]
for p in (4,5,9,10,12,13):                        # unused gate inputs
    nets.append((f"U5.{p}", "GND"))

# --- the module ------------------------------------------------------------
# Waveshare Core2350B: four 2x8 headers. P1 GPIO0-14, P3 GPIO15-29,
# P4 GPIO30-44, P2 GPIO45/46/47 + power and USB.
# GP47 is deliberately absent: it cannot be used at all. On the Core2350B it reaches the header
# through R11, a 0 ohm link to BOOTSEL, and on the PSRAM variants it is the
# PSRAM chip select as well -- which is why main() drives it high and why
# board.md calls GP45 the one genuinely free GPIO. Anything driving it from
# outside, such as the DS3231's open-drain 32K output, would pull BOOTSEL
# low half of every cycle and put the chip in the bootloader at reset.
for gp in range(48):
    if gp == 47: continue
    nets.append((f"A1.GP{gp}", f"GP{gp}"))
nets += [("A1.+3V3","+3V3"), ("A1.GND","GND"), ("A1.VBUS","VBUS"),
         ("A1.RUN","RUN"), ("A1.BOOTSEL","BOOTSEL"),
         ("A1.USB_DM","USB_DM"), ("A1.USB_DP","USB_DP")]

# --- USB, and the BOOTSEL button -------------------------------------------
# The module carries no USB connector and no buttons, so both live here.
# Without them there is no way to flash it: USB is the only practical
# programming path, and BOOTSEL is the only way into the bootloader.
# SW1 is the card's own reset; SW3 is the CPC reset on /BRST.
#
# J10 is a plain 1x5 header, not a receptacle. The socket itself arrives on
# a passive micro-B-to-DIP breakout, which brings the receptacle's five pads
# out at 2.54 mm in their own order -- VCC, D-, D+, ID, GND -- so the header
# is pin-for-pin the connector and nothing on the USB path needs a fine-pitch
# iron. Pin 4 is ID, which the breakout carries and the card ignores.
#
# The shell is the one thing lost: a 5-pin breakout does not bring it out, so
# there is no chassis ground on the USB side.
#
# Being unkeyed, the breakout fits backwards, and backwards puts the host's
# 5 V on pin 5 and ground on pin 1 -- a short across the host, not a
# misbehaving card. Mark pin 1 on the silkscreen.
nets += [("J10.1","VBUS"), ("J10.2","USB_DM"), ("J10.3","USB_DP"),
         ("J10.5","GND"),
         ("SW4.1","BOOTSEL"), ("SW4.2","GND")]

# --- the two reset buttons -------------------------------------------------
# SW1 restarts this card only, by pulling the module's RUN low. SW3 restarts
# the CPC, by pulling the bus reset line on connector pin 40. Expansion
# cards conventionally carry one, and LambdaSpeak 3 does.
nets += [("SW3.1","nBRST"), ("SW3.2","GND"), ("J1.40","nBRST")]

# --- headers, following LambdaSpeak 3's pin order --------------------------
# J2 and J3 are the plain breakouts: the UART and the I2C bus, four pins
# each, signal-power-ground. J2 shares the one UART with the MIDI sockets
# and with J4, so fit a module, a cable or MIDI -- not two at once.
nets += [("J2.Pin_1","GP30"), ("J2.Pin_2","GP31"),
         ("J2.Pin_3","+3V3"), ("J2.Pin_4","GND"),
         ("J3.Pin_1","GP34"), ("J3.Pin_2","GP33"),
         ("J3.Pin_3","+3V3"), ("J3.Pin_4","GND")]

# J4, the MP3 module, in LambdaSpeak 3's order so the module mates with it
# pin for pin: TX, RX, VCC, GND, labelled from OUR side.
#
# The module's own silkscreen reads RX, TX, VCC, GND, and those are from the
# module's perspective -- the Catalex manual is explicit that "TX is the TX
# pin of the MP3 chip". So a header labelled from the host's side, in this
# order, lines up straight: our TX against its RX, our RX against its TX.
# LambdaSpeak 3 solders the module directly onto that header on the back of
# the board, which is the proof it is right.
#
# An earlier version of this file used GND, VCC, TX, RX -- the order the
# manual lists the pins in, which is not the order they are in. That is the
# reverse of this, so the module would only have mated upside down.
#
# It runs from +5 V, not +3V3, for two reasons. The module wants 3.2 V
# minimum and our 3.3 V rail has no margin over that; and it can draw up to
# 200 mA against a 300 mA regulator that is already feeding everything else.
# LambdaSpeak 3 fed it from +5 V for the same reason.
#
# That makes its TX a 5 V output, and GP31 is not 5 V tolerant, so it comes
# back through a divider rather than straight in: 5 x 10/16.8 = 3.0 V. The
# 10 k also sits across GP31 permanently, which the MIDI optocoupler's 1 k
# pull-up still wins -- 3.3 x 10/11 = 3.0 V idle, well above the 2.31 V the
# input needs.
#
# C18 is its own reservoir, at its pins. The module is the biggest transient
# load on the board and VBUS also feeds A1's regulator, which makes the
# audio; before rev 2 the only bulk on that rail was C9, 23.5 mm away at the
# far end of a 0.4 mm track. See docs/rev2.md, "Bulk decoupling at J4".
nets += [("J4.Pin_1","GP30"),   ("J4.Pin_2","MP3_TX"),
         ("J4.Pin_3","VBUS"),  ("J4.Pin_4","GND"),
         ("C18.1","VBUS"),      ("C18.2","GND"),
         ("R21.1","MP3_TX"),    ("R21.2","GP31"),
         ("R22.1","GP31"),      ("R22.2","GND")]

# J5, the DS3231 module: four pins, SCL SDA VCC GND.
#
# The ZS-042's header is six -- 32K, SQW, SCL, SDA, VCC, GND -- and
# LambdaSpeak 3 clipped the first two off and used a four-pin header for
# the rest. Doing the same here keeps the module mounting Michael already
# uses, and it gives GP45 back: with 32K unusable (GP47 is linked to
# BOOTSEL) and SQW now unwired, GP45 is the one genuinely free GPIO on the
# card again.
#
# What is given up is SQW -- an alarm line, or a hardware 1 Hz tick.
# LambdaSpeak 3 never used it, and nothing in this firmware does either.
nets += [("J5.Pin_1","GP34"), ("J5.Pin_2","GP33"),     # SCL, SDA
         ("J5.Pin_3","+3V3"), ("J5.Pin_4","GND")]

# --- audio -----------------------------------------------------------------
nets += [("R1.1","GP32"), ("R1.2","AUD_A"),
         ("C1.1","AUD_A"), ("C1.2","GND"),
         ("R2.1","AUD_A"), ("R2.2","AUD_F"),
         ("C2.1","AUD_F"), ("C2.2","SW2_2"),
         ("C3.1","AUD_BUFA"), ("C3.2","AUD_OUT"),
         ("RV1.1","AUD_OUT"), ("RV1.3","GND"), ("RV1.2","AUD_LVL"),
         ("R16.1","AUD_LVL"), ("R16.2","J9_TIP"),
         ("R17.1","AUD_LVL"), ("R17.2","J9_RING"),
         ("J9.T","J9_TIP"), ("J9.R","J9_RING"), ("J9.S","GND"),
         # SW2 is a 3-way DIP, and its poles are pins 1-6, 2-5 and 3-4 --
         # numbered around the package, not down one side. An earlier
         # version wired 1-2 and 3-4 as if they were poles, which would
         # have shorted the buffer output to ground on the first switch.
         ("SW2.1","AUD_BUFB"), ("SW2.6","SND_A"),      # card audio -> CPC
         ("SW2.2","SW2_2"),    ("SW2.5","GND"),        # filter, one pole or two
         ("SW2.3","MP3_MIX"),  ("SW2.4","MP3_SND"),    # MP3 -> CPC, was LK3
         ("R18.1","SND_A"), ("R18.2","SND_B"),
         ("RV2.1","SND_B"), ("RV2.2","SND_B"), ("RV2.3","SND_C"),
         ("C15.1","SOUND"), ("C15.2","SND_C")]

# --- the port activity lights ----------------------------------------------
# Two 5 mm LEDs on ONE pin, which works because two LEDs in series need
# about 3.9 V and the rail is 3.3: with GP45 as an input, neither conducts
# and both are genuinely dark.
#
#      +3V3 --[R35]--|<-- GP45 -->|--[R36]-- GND
#                     D4 READ      D5 WRITE
#
#   GP45 high  -> D5 lights, a write to one of our ports
#   GP45 low   -> D4 lights, a read
#   GP45 hi-Z  -> both dark, which is the idle state
#
# The stretch to something an eye can see is firmware: the RP2350 is the
# thing answering those cycles, so it sets a deadline and releases the pin
# about 100 ms later. No monostable, no RC.
#
# And it is deliberately NOT wired to /IORQ. A raw /IORQ light would be on
# permanently -- the CPC scans the keyboard through the PPI and drives the
# CRTC and the gate array constantly. Only a decoded indication carries any
# information, and only the firmware can decode it for free.
#
# 220 ohm both sides rather than borrowing RN2's spare 470 ohm elements, so
# the two legs match: about 2.8 mA sourcing and 4.1 mA sinking, against a
# 4 mA drive setting.
nets += [("R35.1","+3V3"),  ("R35.2","LED_RD"),
         ("D4.A","LED_RD"), ("D4.K","GP45"),
         ("D5.A","GP45"),   ("D5.K","LED_WR"),
         ("R36.1","LED_WR"),("R36.2","GND")]

# --- the output buffer, and the two links that replace it ------------------
# Two unity-gain followers, one per destination, both fed from the filter
# node F. Without them the line out and the CPC injection both hang off
# RV1's wiper and RV2 moves the line-out level by 2.9 dB; fed separately
# from F they do not interact at all.
#
# LK1 and LK2 short F straight to the two output nodes, for a board built
# without U6. That still splits the paths at F's 2 kohm rather than the
# wiper's 5 kohm, which is 1.8 dB -- better than the arrangement they
# replace. Fit the links or fit U6, never both: with the chip in, a link
# would short its output back to the filter.
#
# The CPC path now carries the full filter output rather than RV1's
# attenuated one, which is what LambdaSpeak 3 and FS do -- R18 + RV2 spans
# 4.7-14.7 kohm around the 10 kohm both of them inject through.
nets += [("U6.3","AUD_F"),  ("U6.1","AUD_BUFA"), ("U6.2","AUD_BUFA"),
         ("U6.5","AUD_F"),  ("U6.7","AUD_BUFB"), ("U6.6","AUD_BUFB"),
         ("U6.8","+3V3"),   ("U6.4","GND"),
         ("C16.1","+3V3"),  ("C16.2","GND"),
         ("LK1.Pin_1","AUD_F"), ("LK1.Pin_2","AUD_BUFA"),
         ("LK2.Pin_1","AUD_F"), ("LK2.Pin_2","AUD_BUFB")]

# --- the MP3 module's own audio, into the CPC ------------------------------
# The YX5300 board brings its audio out on a headphone jack and nothing
# else, so J8 is a 3.5 mm socket and a short patch lead joins the two. The
# CPC's SOUND pin is mono, so the two channels are summed passively.
#
# 22 k each. Both earlier boards inject into SOUND through 10 k, and for
# correlated material two 22 k in parallel is 11 k -- the same order, from
# resistors that are also doing the summing. There is no trimmer because
# there is already a level control: the YX5300 takes a 30-step volume
# command from the CPC, and a trimmer would only duplicate it.
#
# SW2.3 takes the route out altogether -- it was a link, LK3, until the
# switch grew a third pole. C17 blocks the DC on SOUND.
nets += [("J8.T","MP3_L"), ("J8.R","MP3_R"), ("J8.S","GND"),
         ("R23.1","MP3_L"), ("R23.2","MP3_MIX"),
         ("R24.1","MP3_R"), ("R24.2","MP3_MIX"),
         ("C17.1","SOUND"), ("C17.2","MP3_SND"),
         # ... and to the line out, so one amplifier can stay plugged in.
         # R16 and R17 rise from 100R to 10k to make J9 a summing node:
         # at 100R the jack is driven from the wiper at nearly zero ohms
         # and 10k of MP3 alongside it would be inaudible. Each channel
         # keeps its own resistor rather than being summed first, so the
         # line out stays stereo while the CPC gets mono.
         ("R25.1","MP3_L"), ("R25.2","J9_TIP"),
         ("R26.1","MP3_R"), ("R26.2","J9_RING")]

# --- the parts the bill of materials listed and the netlist had lost -------
# C13, C14 and J11 were in board.md's table and in no net, which is the
# same class of miss as J2 and J3: a part that exists on paper, is bought,
# and has nowhere to go on the board.
nets += [("C13.1","+3V3"), ("C13.2","GND"),      # decoupling at A1
         ("C14.1","+3V3"), ("C14.2","GND"),      # bulk beside U1-U4
         ("J11.Pin_1","SWDIO"), ("J11.Pin_2","SWCLK"), ("J11.Pin_3","GND"),
         ("A1.SWDIO","SWDIO"), ("A1.SWCLK","SWCLK")]

# --- MIDI ------------------------------------------------------------------
nets += [("J6.4","MIDI_IN_A"), ("R19.1","MIDI_IN_A"), ("R19.2","OK1_ANODE"),
         ("OK1.2","OK1_ANODE"), ("D2.K","OK1_ANODE"),
         ("J6.5","OK1_CATHODE"), ("OK1.3","OK1_CATHODE"), ("D2.A","OK1_CATHODE"),
         ("J6.2","GND"),
         ("OK1.5","GND"), ("OK1.8","+3V3"),
         ("OK1.6","GP31"), ("R20.1","GP31"), ("R20.2","+3V3"),
         ("R14.1","+3V3"), ("R14.2","J7_4"), ("J7.4","J7_4"),
         ("R15.1","GP30"), ("R15.2","J7_5"), ("J7.5","J7_5"),
         ("J7.2","GND")]

# --- LED bar, ten segments, series resistors on the cathode side -----------
# The resistors sit between the cathodes and ground, not between the GPIO and
# the anodes. Series is series and the LED cannot tell the difference, but on
# this side all ten share one node -- ground -- which is what lets a single
# bussed network replace ten discrete resistors: RN1 pin 1 is the common bus.
#
# The cost is the trick in board.md: pull DS1 out of its socket and the
# segment pins are an 8-bit output port. They used to present GPIO through
# 330 ohm, current-limited; now they present the GPIO directly.
# Two networks rather than one eleven-pin part, because a SIP-9 and a SIP-5
# are what is already in the parts drawer: eight segments on RN1, two on RN2.
for i in range(10):
    rn, pin = ("RN1", i + 2) if i < 8 else ("RN2", i - 8 + 2)
    nets += [(f"DS1.{i+1}",  f"GP{35+i}"),           # GPIO straight to the anode
             (f"DS1.{i+11}", f"DS1_K{i}"),           # and out via the network
             (f"{rn}.{pin}", f"DS1_K{i}")]
nets += [("RN1.1", "GND"), ("RN2.1", "GND")]         # the common buses

# --- power -----------------------------------------------------------------
# D1's cathode goes to VBUS, which is the module's 5 V input and the only
# 5 V pad it brings out -- there is no VSYS on a Core2350B. It used to go to
# a "+5V" net of its own that reached C9 and nothing else, so the CPC's
# supply stopped at a reservoir capacitor and the card would only ever have
# run with USB plugged in.
#
# D1 points one way only: anode on the CPC, cathode on the card. Current
# can flow from the CPC into the card and never the other way, so USB can
# not feed the CPC's +5 V rail under any circumstance. That is the whole
# reason the diode is there, and being a Schottky costs only 0.3 V of it.
#
# So the card takes whichever source is present. With both, the USB host is
# the higher of the two, D1 sits reverse-biased and the host carries the
# card -- still with no path into the CPC.
#
# One consequence to know rather than to fix: VBUS is the module's USB rail
# as well as its supply, so when the CPC is powering the card, J10 pin 1 --
# and the breakout plugged onto it -- sits at about 4.7 V. That is 4.7 V on
# the card's USB socket, not on the CPC. Every Pico on a carrier board does
# the same thing.
nets += [("D1.A","VCC"), ("D1.K","VBUS"),
         ("C9.1","VBUS"), ("C9.2","GND"),
         ("C11.1","+3V3"), ("C11.2","GND"),
         ("SW1.1","RUN"), ("SW1.2","GND"),
         ("C12.1","RUN"), ("C12.2","GND"),          # debounce across SW1
         ("R3.1","ROMDIS_OUT"), ("R3.2","GND")]
for i,ref in enumerate(("C4","C5","C6","C7","C8","C10")):
    nets += [(f"{ref}.1","+3V3"), (f"{ref}.2","GND")]

# connector pins that are simply nets of their own name
for pin, sig in J1.items():
    if sig in ("GND","VCC"):            nets.append((f"J1.{pin}", "GND" if sig=="GND" else "VCC"))
    elif sig == "SOUND":                nets.append((f"J1.{pin}", "SOUND"))
    elif sig.lstrip('/') in [s.lstrip('/') for s in
         ("A0","A1","A2","A3","A4","A5","A6","A7","A8","A9","A10","A11","A12",
          "A13","A14","A15","D0","D1","D2","D3","D4","D5","D6","D7",
          "nIORQ","nRD","nWR","nROMEN","nRSET")]:
        nets.append((f"J1.{pin}", sig))
    elif sig == "ROMDIS":               nets.append((f"J1.{pin}", "ROMDIS_OUT"))

by_net = defaultdict(list)
for node, net in nets:
    if net: by_net[net].append(node)

if __name__ == "__main__":
  if "--json" in sys.argv:
    json.dump({n: sorted(v) for n, v in by_net.items()}, sys.stdout, indent=1)
  else:
    print(f"{len(by_net)} nets, {len(nets)} connections\n")
    for net in sorted(by_net, key=lambda n: (len(by_net[n]) < 3, n)):
        nodes = sorted(set(by_net[net]))
        flag = "  <-- single node" if len(nodes) == 1 else ""
        print(f"{net:14s} {' '.join(nodes)}{flag}")
