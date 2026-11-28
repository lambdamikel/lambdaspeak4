# Conventions, taken from Perfect Paul II

The point of copying these is that a board built to them already exists and
works, so the schematic here should look familiar rather than inventive.

## Libraries

Perfect Paul II carries **no project-local `sym-lib-table` or
`fp-lib-table`** — everything comes from the global libraries, plus two
installed separately (`MA_Connector_AppleII`, `Module_RaspberryPi_Pico`).

This project needs the same treatment for `cpc.kicad_sym` and the Core2350B,
so they are either installed globally or added to a project table. The
converted CPC library lives in `lib/` either way. (Settled: project tables.
`sym-lib-table` and `fp-lib-table` name every library in `lib/` through
`${KIPRJMOD}`, so nothing has to be installed.)

## Symbols

| part | symbol | note |
|---|---|---|
| 74LVC245 | `74xx:74LS245` (`U1`); `ls4:74LVC245_A2B` (`U2`-`U4`) | the LVC part shares the pinout; the value field carries the real number. A2B makes A inputs and B outputs, for ERC |
| 74LVC32 | `74xx:74LS32` | same |
| passives | `Device:R`, `Device:C`, `Device:C_Polarized`, `Device:D`, `Device:D_Schottky`, `Device:LED` | |
| resistor networks | `Device:R_Network08`, `Device:R_Network04` | `RN1`, `RN2` |
| op-amp | `ls4:MCP6002` | built by `gen_symbols.py`, flattened from KiCad's `extends` |
| jacks | `Connector_Audio:AudioJack3` | `J8`, `J9` |
| trimmers | `Device:R_Potentiometer` | |
| switches | `Switch:SW_Push`, `Switch:SW_DIP_x03` | Perfect Paul II uses `x04` |
| optocoupler | `Isolator:6N138` | value `6N137`, the part fitted: same pins except 7, left open |
| MIDI | `Connector:DIN-5_180degree` | |
| CPC bus | `cpc:CPC_EXPANSION_PORT` | converted from LambdaSpeak 1.5; pin numbering verified |
| module | `core2350b:Core2350B` | drawn by `gen_core2350b.py` |
| LED bar | `bargraph:LED_Bargraph_10` | drawn by `gen_bargraph.py`; KiCad has no bar-graph symbol |

## Footprints

Straight from Perfect Paul II, so the parts bin already matches:

| | |
|---|---|
| `Package_SO:SOIC-20W_7.5x12.8mm_P1.27mm` | U1–U4, the '245s |
| `Package_SO:SOIC-14_3.9x8.7mm_P1.27mm` | U5, the '32 |
| `Resistor_THT:R_Axial_DIN0207_L6.3mm_D2.5mm_P7.62mm_Horizontal` | all resistors |
| `Capacitor_THT:C_Disc_D7.0mm_W2.5mm_P5.00mm` | ceramics |
| `Capacitor_THT:CP_Radial_D5.0mm_P2.50mm` | electrolytics |
| `Diode_THT:D_DO-41_SOD81_P10.16mm_Horizontal` | D1 and D6, the 1N5817s |
| `Potentiometer_THT:Potentiometer_Piher_PT-6-V_Vertical` | RV1, RV2 — the same Piher trimmer the BOM already specifies |
| `Button_Switch_THT:SW_PUSH_6mm` | SW1, SW3, SW4 |

Perfect Paul II footprints its Pico from KiCad's stock
`Module_RaspberryPi_Pico:RaspberryPi_Pico_Common`. There is no stock
equivalent for the Core2350B, so that one is drawn — see `README.md`.
