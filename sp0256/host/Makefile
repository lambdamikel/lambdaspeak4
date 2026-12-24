# Host build of the SP0256-AL2 emulation, for rendering WAVs without hardware.
CFLAGS   = -O2 -std=gnu11 -I../vendor -I../src -Wall
CXXFLAGS = -O2 -std=gnu++11 -I../vendor -I../src -Wall
#  Every object depends on every header. Crude, and right: without this,
#  changing LS4_FIRMWARE_VERSION from 40 to 100 left proto_test reporting 40
#  and passing, because nothing said proto_test.o depends on ls4_proto.h. A
#  test that cannot see a change is worse than no test.
HDRS = $(wildcard ../src/*.h) $(wildcard ../vendor/*.h)

COMMON = sp0256.o sp0256_al2.o sp0256_rom.o sp0256_speak.o
OBJS = $(COMMON) render_wav.o
OBJS2 = $(COMMON) ls4_proto.o allophone_map.o lambdadrum.o psg.o playcity.o ls4_rtc.o ls4_serial.o ls4_serial_mode.o ls4_leds.o rom_emu.o nrl.o cpc_stream.o
OBJS3 = $(COMMON) ls4_proto.o allophone_map.o lambdadrum.o psg.o playcity.o ls4_rtc.o ls4_serial.o ls4_serial_mode.o ls4_leds.o rom_emu.o nrl.o drum_demo.o

all: render_wav cpc_stream allo2dec drum_demo proto_test second_utterance say_rules sayspo_test hold_test drumdef_test dsk_test upd765_test fdcsim geometry_test sector_test psg_test playcity_test pcreplay pwm_shape_test opl3_test

#  An explicit extra prerequisite. A pattern rule with no recipe does NOT
#  add prerequisites to existing explicit rules, which is why the first
#  attempt at this still reported the old version.
$(sort $(COMMON) $(OBJS) $(OBJS2) $(OBJS3) say_rules.o second_utterance.o \
       proto_test.o sayspo_test.o hold_test.o allo2dec.o drumdef_test.o \
       dsk.o dsk_test.o upd765.o upd765_test.o psg.o psg_test.o playcity.o playcity_test.o pcreplay.o): $(HDRS)


render_wav: $(OBJS)
	$(CXX) -o $@ $(OBJS)

cpc_stream: $(OBJS2)
	$(CXX) -o $@ $(OBJS2) -lm

pwm_shape_test: pwm_shape_test.c ../src/pwm_shape.h
	$(CC) $(CFLAGS) -o $@ pwm_shape_test.c -lm

opl3_test: opl3_test.c ../src/opl3.c ../src/opl_dev.c ../src/opl_demo.c $(HDRS)
	$(CC) $(CFLAGS) -o $@ opl3_test.c ../src/opl_dev.c ../src/opl_demo.c -lm

nrl.o: ../src/nrl.c ; $(CC) $(CFLAGS) -c -o $@ $<
dsk.o: ../src/dsk.c ; $(CC) $(CFLAGS) -c -o $@ $<

fdcsim: upd765.o dsk.o fdc.o fdcsim.o
	$(CC) $(CFLAGS) -o $@ $^
geometry_test: upd765.o dsk.o geometry_test.o
	$(CC) $(CFLAGS) -o $@ $^
sector_test: upd765.o dsk.o sector_test.o
	$(CC) $(CFLAGS) -o $@ $^

fdc.o: ../src/fdc.c
	$(CC) $(CFLAGS) -c -o $@ $<

dsk_test: dsk.o dsk_test.o
	$(CC) -o $@ dsk.o dsk_test.o

upd765.o: ../src/upd765.c ; $(CC) $(CFLAGS) -c -o $@ $<

upd765_test: dsk.o upd765.o upd765_test.o
	$(CC) -o $@ dsk.o upd765.o upd765_test.o

psg.o: ../src/psg.c ../src/psg.h ../src/psg_blep.h ; $(CC) $(CFLAGS) -c -o $@ $<

psg_test: psg.o psg_test.o
	$(CC) -o $@ psg.o psg_test.o -lm

playcity.o: ../src/playcity.c ../src/psg.h ; $(CC) $(CFLAGS) -c -o $@ $<

playcity_test: psg.o playcity.o playcity_test.o
	$(CC) -o $@ psg.o playcity.o playcity_test.o

pcreplay: psg.o playcity.o pcreplay.o
	$(CC) -o $@ psg.o playcity.o pcreplay.o
say_rules.o: say_rules.c ; $(CC) $(CFLAGS) -c -o $@ $<
say_rules: say_rules.o nrl.o sp0256_rom.o sp0256_al2.o
	$(CXX) -o $@ say_rules.o nrl.o sp0256_rom.o sp0256_al2.o

second_utterance.o: second_utterance.c ; $(CC) $(CFLAGS) -c -o $@ $<
second_utterance: second_utterance.o $(COMMON)
	$(CXX) -o $@ second_utterance.o $(COMMON)

hold_test.o: hold_test.c ; $(CC) $(CFLAGS) -c -o $@ $<
hold_test: hold_test.o $(COMMON)
	$(CXX) -o $@ hold_test.o $(COMMON)

sp0256.o: ../vendor/sp0256.c ; $(CC) $(CFLAGS) -c -o $@ $<
sp0256_al2.o: ../vendor/sp0256_al2.cpp ; $(CXX) $(CXXFLAGS) -c -o $@ $<
sp0256_rom.o: ../src/sp0256_rom.cpp ; $(CXX) $(CXXFLAGS) -c -o $@ $<
sp0256_speak.o: ../src/sp0256_speak.c ; $(CC) $(CFLAGS) -c -o $@ $<
render_wav.o: render_wav.c ; $(CC) $(CFLAGS) -c -o $@ $<

ls4_proto.o: ../src/ls4_proto.c ; $(CC) $(CFLAGS) -c -o $@ $<
allophone_map.o: ../src/allophone_map.c ; $(CC) $(CFLAGS) -c -o $@ $<
lambdadrum.o: ../src/lambdadrum.c ; $(CC) $(CFLAGS) -c -o $@ $<
ls4_rtc.o: ../src/ls4_rtc.c ; $(CC) $(CFLAGS) -c -o $@ $<
rom_emu.o: ../src/rom_emu.c ; $(CC) $(CFLAGS) -c -o $@ $<
ls4_serial_mode.o: ../src/ls4_serial_mode.c ; $(CC) $(CFLAGS) -c -o $@ $<
ls4_leds.o: ../src/ls4_leds.c ; $(CC) $(CFLAGS) -c -o $@ $<
ls4_serial.o: ../src/ls4_serial.c ; $(CC) $(CFLAGS) -c -o $@ $<
drum_demo.o: drum_demo.c ; $(CC) $(CFLAGS) -c -o $@ $<
drumdef_test.o: drumdef_test.c ; $(CC) $(CFLAGS) -c -o $@ $<

OBJS4 = $(COMMON) ls4_proto.o allophone_map.o lambdadrum.o psg.o playcity.o ls4_rtc.o ls4_serial.o ls4_serial_mode.o ls4_leds.o rom_emu.o nrl.o drumdef_test.o
drumdef_test: $(OBJS4)
	$(CXX) -o $@ $(OBJS4) -lm

drum_demo: $(OBJS3)
	$(CXX) -o $@ $(OBJS3) -lm

sayspo_test.o: sayspo_test.c ; $(CC) $(CFLAGS) -c -o $@ $<
sayspo_test: ls4_proto.o allophone_map.o lambdadrum.o psg.o playcity.o ls4_rtc.o ls4_serial.o ls4_serial_mode.o ls4_leds.o rom_emu.o nrl.o $(COMMON) sayspo_test.o
	$(CXX) -o $@ ls4_proto.o allophone_map.o lambdadrum.o psg.o playcity.o ls4_rtc.o ls4_serial.o ls4_serial_mode.o ls4_leds.o rom_emu.o nrl.o $(COMMON) sayspo_test.o

proto_test.o: proto_test.c ; $(CC) $(CFLAGS) -c -o $@ $<
proto_test: ls4_proto.o allophone_map.o lambdadrum.o psg.o playcity.o ls4_rtc.o ls4_serial.o ls4_serial_mode.o ls4_leds.o rom_emu.o nrl.o $(COMMON) proto_test.o
	$(CXX) -o $@ ls4_proto.o allophone_map.o lambdadrum.o psg.o playcity.o ls4_rtc.o ls4_serial.o ls4_serial_mode.o ls4_leds.o rom_emu.o nrl.o $(COMMON) proto_test.o -lm
allo2dec.o: allo2dec.c ; $(CC) $(CFLAGS) -c -o $@ $<

allo2dec: allo2dec.o allophone_map.o
	$(CC) -o $@ allo2dec.o allophone_map.o
cpc_stream.o: cpc_stream.c ; $(CC) $(CFLAGS) -c -o $@ $<

clean: ; rm -f proto_test proto_test.o sayspo_test sayspo_test.o say_rules say_rules.o nrl.o second_utterance second_utterance.o hold_test hold_test.o $(COMMON) render_wav.o cpc_stream.o ls4_proto.o allophone_map.o lambdadrum.o psg.o playcity.o ls4_rtc.o ls4_serial.o ls4_serial_mode.o ls4_leds.o rom_emu.o allo2dec.o drum_demo.o render_wav cpc_stream allo2dec drum_demo drum_demo
