10 REM LambdaDrum - An 8 Bit 16 kHz PCM Drum Computer
20 REM (C) 2019 by LambdaMikel, ported to LambdaSpeak AI 2026
30 MODE 1
40 PRINT "LambdaDrum":PRINT "An 8 Bit 16 kHz PCM Drum Computer"
50 PRINT "(C) 2019 by LambdaMikel":PRINT
60 PRINT "0 = Bass        5 = Finger"
70 PRINT "1 = Snare       6 = Ride"
80 PRINT "2 = HiHat Cl    7 = Crash"
90 PRINT "3 = HiHat Op    8 = Lowest Tom"
100 PRINT "4 = Clap        9 = Low Tom"
110 PRINT ". = Mid Tom     c = Cymbal"
120 PRINT "x = QUIT PCM MODE":PRINT
130 REM reset, then wait for READY
140 OUT &FBEE,255
150 FOR i=1 TO 100:NEXT:WAIT &FBEE,255
155 REM arrays default to 10 elements, and there are twelve voices
157 DIM v(12),l(12),c(12)
160 REM page and length of each voice, as tools/kitloader.py laid the kit out
170 v(0)=1:l(0)=8
180 v(1)=9:l(1)=12
190 v(2)=35:l(2)=5
200 v(3)=40:l(3)=12
210 v(4)=21:l(4)=12
220 v(5)=33:l(5)=2
230 v(6)=82:l(6)=34
240 v(7)=116:l(7)=44
250 v(8)=62:l(8)=10
260 v(9)=52:l(9)=10
270 v(10)=72:l(10)=10
280 v(11)=160:l(11)=34
290 REM which of the four channels each voice gets, so a long voice is not
300 REM cut off by the next hit on the same channel
310 c(0)=1:c(1)=2:c(2)=3:c(3)=3:c(4)=2:c(5)=4
320 c(6)=2:c(7)=4:c(8)=4:c(9)=3:c(10)=3:c(11)=1
330 REM speed: a delay in 2.5 MHz ticks on LambdaSpeak 3, where anything
340 REM below 156 simply ran the EEPROM flat out at about 16 kHz
350 s=5
360 OUT &FBEE,&FD
370 a$=INKEY$:IF a$="" THEN 370
380 IF a$="x" THEN 500
390 i=-1
400 IF a$="." THEN i=10
410 IF a$="c" THEN i=11
420 IF a$>="0" AND a$<="9" THEN i=ASC(a$)-48
430 IF i<0 THEN 370
440 REM every parameter byte is preceded by a 0, which is the separator
450 OUT &FBEE,0:OUT &FBEE,c(i)
460 OUT &FBEE,0:OUT &FBEE,v(i)
470 OUT &FBEE,0:OUT &FBEE,l(i)
480 OUT &FBEE,0:OUT &FBEE,s
490 GOTO 370
500 REM channel 255 leaves the mode
510 OUT &FBEE,0:OUT &FBEE,255
520 PRINT "Bye."
530 END
