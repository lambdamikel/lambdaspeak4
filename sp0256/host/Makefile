# Host build of the SP0256-AL2 emulation, for rendering WAVs without hardware.
CFLAGS   = -O2 -std=gnu11 -I../vendor -I../src -Wall
CXXFLAGS = -O2 -std=gnu++11 -I../vendor -I../src -Wall
COMMON = sp0256.o sp0256_al2.o sp0256_rom.o sp0256_speak.o
OBJS = $(COMMON) render_wav.o
OBJS2 = $(COMMON) ls4_proto.o cpc_stream.o

all: render_wav cpc_stream

render_wav: $(OBJS)
	$(CXX) -o $@ $(OBJS)

cpc_stream: $(OBJS2)
	$(CXX) -o $@ $(OBJS2) -lm

sp0256.o: ../vendor/sp0256.c ; $(CC) $(CFLAGS) -c -o $@ $<
sp0256_al2.o: ../vendor/sp0256_al2.cpp ; $(CXX) $(CXXFLAGS) -c -o $@ $<
sp0256_rom.o: ../src/sp0256_rom.cpp ; $(CXX) $(CXXFLAGS) -c -o $@ $<
sp0256_speak.o: ../src/sp0256_speak.c ; $(CC) $(CFLAGS) -c -o $@ $<
render_wav.o: render_wav.c ; $(CC) $(CFLAGS) -c -o $@ $<

ls4_proto.o: ../src/ls4_proto.c ; $(CC) $(CFLAGS) -c -o $@ $<
cpc_stream.o: cpc_stream.c ; $(CC) $(CFLAGS) -c -o $@ $<

clean: ; rm -f $(COMMON) render_wav.o cpc_stream.o ls4_proto.o render_wav cpc_stream
