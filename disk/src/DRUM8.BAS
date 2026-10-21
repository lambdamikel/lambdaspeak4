10 REM LambdaDrum note mode: eight voices, and no page arithmetic
20 REM LambdaSpeak AI, 2026
30 MODE 1
40 PRINT "LambdaDrum - Note Mode":PRINT
50 PRINT "Eight channels, and the card knows what each"
60 PRINT "sample is: its rate and the pitch it sounds."
70 PRINT "So a hit is a sample number and a note, not a"
80 PRINT "page number and a delay.":PRINT
90 PRINT "1 Bass   5 HiHat cl  9 Midtom"
100 PRINT "2 Snare  6 HiHat op  0 Ride"
110 PRINT "3 Clap   7 Lotom     c Crash"
120 PRINT "4 Finger 8 Lolotom   y Cymbal"
130 PRINT:PRINT "+ / - shift the pitch a semitone,"
140 PRINT "SPACE returns it to the recorded pitch."
145 PRINT "x = QUIT":PRINT
150 OUT &FBEE,255
160 FOR i=1 TO 100:NEXT:WAIT &FBEE,255
170 REM &C1 is note mode; the next byte is how many channels
180 OUT &FBEE,&C1:OUT &FBEE,8
190 ch=0:n=60
200 a$=INKEY$:IF a$="" THEN 200
210 IF a$="x" THEN 400
215 IF a$="+" THEN n=n+1:GOTO 445
217 IF a$="-" THEN n=n-1:GOTO 445
219 IF a$=" " THEN n=60:GOTO 445
220 sm=-1
230 IF a$>="1" AND a$<="9" THEN sm=ASC(a$)-48
240 IF a$="0" THEN sm=10
250 IF a$="c" THEN sm=11
260 IF a$="y" THEN sm=12
310 IF sm<1 THEN 200
320 REM round robin, so a long voice is never cut off by the next hit
330 ch=(ch+1) MOD 8
340 REM 0,channel 0,sample 0,note 0,velocity - sample is 1-based on the wire
350 OUT &FBEE,0:OUT &FBEE,ch+1
360 OUT &FBEE,0:OUT &FBEE,sm
370 OUT &FBEE,0:OUT &FBEE,n
380 OUT &FBEE,0:OUT &FBEE,200
390 GOTO 200
445 PRINT "note";n;"- root is 60":GOTO 200
400 OUT &FBEE,0:OUT &FBEE,255
410 PRINT "Bye."
420 END
