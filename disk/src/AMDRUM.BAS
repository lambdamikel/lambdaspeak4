10 REM LambdaSpeak AI -- Amdrum: does &FFxx reach the DAC?
20 REM
30 REM Amdrum is a DMA-less 8-bit DAC. One OUT to &FFxx
40 REM is one PCM sample, and the sample rate is however
50 REM fast the Z80 manages. There is no handshake, no
60 REM status byte and nothing to poll -- so this is the
70 REM one protocol here that cannot be tested by
80 REM reading anything. Either you hear it or you do not.
90 REM
100 MODE 2
110 PRINT "Amdrum -- PCM straight to the DAC"
120 PRINT
130 PRINT "Three sawtooth notes, then a rising sweep."
140 PRINT "A sawtooth uses all 256 levels, so a stuck"
150 PRINT "data bit buzzes instead of hiding. The sweep"
160 PRINT "should climb smoothly, not in steps."
170 PRINT
180 REM Reach a known mode: &FF 20 leaves serial mode,
190 REM the second &FF resets from a speech mode. The
200 REM machine code sends &E3 itself.
210 OUT &FBEE,255:OUT &FBEE,20:OUT &FBEE,255
211 REM &DF stops any speech. Without it the 20 above
212 REM -- an allophone, outside serial mode -- is left
213 REM sustaining for ever, the speech core runs on,
214 REM and the main loop has less time for everything.
215 OUT &FBEE,&DF
220 MEMORY &2800-1
230 LOAD"AMDRUM.BIN"
240 INPUT "Delay, 1 slowest 60 (18 is a good start)";d
250 IF d<1 OR d>60 THEN 240
260 POKE &2803,d
270 n=6000
280 POKE &2804,n-INT(n/256)*256
290 POKE &2805,INT(n/256)
300 tot=3*n+19*300
310 PRINT
320 PRINT "playing";tot;"samples ..."
330 t=TIME
340 CALL &2800
350 e=TIME
360 s=(e-t)/300
370 PRINT
380 IF s<=0 THEN PRINT "timer did not move":GOTO 420
390 PRINT "took";s;"seconds"
400 PRINT "sample rate =";INT(tot/s);"Hz"
410 PRINT "(the original Amdrum ran near 15 kHz)"
420 PRINT
430 PRINT "Heard nothing? The card must be in Amdrum"
440 PRINT "mode, which the code above sets with &E3 --"
450 PRINT "check 'a' on the USB console for the mixer,"
460 PRINT "and 'd' for matched writes to our ports."
470 PRINT
480 PRINT "Then try the real thing: AmDrum.dsk. Set"
490 PRINT "the mode with OUT &FBEE,&E3 first, because"
500 PRINT "a genuine Amdrum needs no mode select and"
510 PRINT "the 1980s software does not know to ask."
520 PRINT "The card ignores the CPC reset line, so the"
530 PRINT "mode survives swapping discs and rebooting."
