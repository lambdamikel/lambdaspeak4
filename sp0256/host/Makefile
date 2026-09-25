# Host build of the SP0256-AL2 emulation, for rendering WAVs without hardware.
CFLAGS   = -O2 -std=gnu11 -I../vendor -I../src -Wall
CXXFLAGS = -O2 -std=gnu++11 -I../vendor -I../src -Wall
OBJS = sp0256.o sp0256_al2.o sp0256_rom.o sp0256_speak.o render_wav.o

render_wav: $(OBJS)
	$(CXX) -o $@ $(OBJS)

sp0256.o: ../vendor/sp0256.c ; $(CC) $(CFLAGS) -c -o $@ $<
sp0256_al2.o: ../vendor/sp0256_al2.cpp ; $(CXX) $(CXXFLAGS) -c -o $@ $<
sp0256_rom.o: ../src/sp0256_rom.cpp ; $(CXX) $(CXXFLAGS) -c -o $@ $<
sp0256_speak.o: ../src/sp0256_speak.c ; $(CC) $(CFLAGS) -c -o $@ $<
render_wav.o: render_wav.c ; $(CC) $(CFLAGS) -c -o $@ $<

clean: ; rm -f $(OBJS) render_wav
