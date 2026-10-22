10 REM LambdaDrum note mode: eight voices, and no page arithmetic
20 REM LambdaSpeak AI, 2026
30 MODE 2
40 PRINT "LambdaDrum - Note Mode":PRINT
50 PRINT "Eight channels, and the card knows what each"
60 PRINT "sample is: its rate and the pitch it sounds."
70 PRINT "So a hit is a sample number and a note, not a"
80 PRINT "page number and a delay.":PRINT
90 PRINT "1 Bass   5 HiHat cl  9 Midtom"
100 PRINT "2 Snare  6 HiHat op  0 Ride"
110 PRINT "3 Clap   7 Lotom     c Crash"
120 PRINT "4 Finger 8 Lolotom   y Cymbal"
130 PRINT:PRINT "Pitch: + / - a semitone, > / < an"
132 PRINT "octave, SPACE back to the recorded pitch."
134 PRINT "Each of those REPLAYS the last sample, so"
136 PRINT "you can hear the change. A semitone on a"
138 PRINT "kick drum is very subtle; try > and <."
140 PRINT
142 PRINT "x quits AND silences the voices. If you"
144 PRINT "ESC out instead they keep sounding until"
146 PRINT "they end -- the card is its own device, and"
148 PRINT "a crash is nearly two seconds long."
149 PRINT
150 OUT &FBEE,255
160 FOR i=1 TO 100:NEXT:WAIT &FBEE,255
170 REM &C1 is note mode; the next byte is how many channels
180 OUT &FBEE,&C1:OUT &FBEE,8
190 ch=0:n=60:ls=1
200 a$=INKEY$:IF a$="" THEN 200
210 IF a$="x" THEN 400
215 IF a$="+" THEN n=n+1:sm=ls:GOTO 320
216 IF a$=">" THEN n=n+12:sm=ls:GOTO 320
217 IF a$="-" THEN n=n-1:sm=ls:GOTO 320
218 IF a$="<" THEN n=n-12:sm=ls:GOTO 320
219 IF a$=" " THEN n=60:sm=ls:GOTO 320
220 sm=-1
230 IF a$>="1" AND a$<="9" THEN sm=ASC(a$)-48
240 IF a$="0" THEN sm=10
250 IF a$="c" THEN sm=11
260 IF a$="y" THEN sm=12
310 IF sm<1 THEN 200
320 REM round robin, so a long voice is never cut off by the next hit
325 IF n<0 THEN n=0
326 IF n>127 THEN n=127
327 ls=sm:PRINT "sample";sm;"note";n;"(root 60)"
330 ch=(ch+1) MOD 8
340 REM 0,channel 0,sample 0,note 0,velocity - sample is 1-based on the wire
350 OUT &FBEE,0:OUT &FBEE,ch+1
360 OUT &FBEE,0:OUT &FBEE,sm
370 OUT &FBEE,0:OUT &FBEE,n
380 OUT &FBEE,0:OUT &FBEE,200
390 GOTO 200
400 REM A reset stops every voice; the quintuple
405 REM terminator alone would leave them ringing.
406 OUT &FBEE,0:OUT &FBEE,255
407 FOR i=1 TO 50:NEXT
408 OUT &FBEE,255
410 PRINT "Bye - voices stopped."
420 END
