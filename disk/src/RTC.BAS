10 REM LambdaSpeak AI -- the DS3231 clock: read, speak, set
20 REM
30 REM Getters use &C7 handshake mode: one command, one
40 REM read, one value. Without it a getter answers with
50 REM a sequence -- value, 0, 255, 0, READY -- and you
60 REM must watch for the 255 and take what came before.
70 REM &C7 is far easier from BASIC.
80 REM
90 REM The getter bytes are NOT in the obvious order:
100 REM &D3 is hours, &D4 minutes, &D5 seconds.
110 MODE 2
120 OUT &FBEE,255:OUT &FBEE,20:OUT &FBEE,255
130 FOR t=1 TO 400:NEXT
140 OUT &FBEE,&EE
150 OUT &FBEE,&C7
160 PRINT "LambdaSpeak AI -- DS3231 clock"
170 PRINT
180 GOSUB 1000
190 PRINT
200 PRINT "r read again     t speak the time"
210 PRINT "s set the time   a speak the date"
220 PRINT "d set the date   c speak the temperature"
230 PRINT "q quit"
240 PRINT
250 a$=INKEY$:IF a$="" THEN 250
260 IF a$="q" THEN END
270 IF a$="r" THEN GOSUB 1000:GOTO 250
280 IF a$="t" THEN OUT &FBEE,&DD:GOTO 250
290 IF a$="a" THEN OUT &FBEE,&DC:GOTO 250
300 IF a$="c" THEN OUT &FBEE,&D1:GOTO 250
310 IF a$="s" THEN GOSUB 2000:GOSUB 1000:GOTO 250
320 IF a$="d" THEN GOSUB 3000:GOSUB 1000:GOTO 250
330 GOTO 250
1000 REM -- read every value and print it
1010 OUT &FBEE,&D3:hh=INP(&FBEE)
1020 OUT &FBEE,&D4:mm=INP(&FBEE)
1030 OUT &FBEE,&D5:ss=INP(&FBEE)
1040 OUT &FBEE,&D9:wd=INP(&FBEE)
1050 OUT &FBEE,&D8:dd=INP(&FBEE)
1060 OUT &FBEE,&D7:mo=INP(&FBEE)
1070 OUT &FBEE,&D6:yy=INP(&FBEE)
1080 OUT &FBEE,&D2:tc=INP(&FBEE)
1090 REM Plain printing: BASIC puts a space before a
1091 REM number and does not pad, so this reads
1092 REM "time 9 : 5 : 7". Ugly and unambiguous, which
1093 REM is the right trade for a test program.
1100 PRINT "time   ";hh;":";mm;":";ss
1110 PRINT "date   20";yy;"-";mo;"-";dd;"  weekday";wd
1120 PRINT "temp  ";tc;"C   (negatives read back as 0)"
1130 PRINT "raw    D3=";hh;" D4=";mm;" D5=";ss;" D9=";wd;" D8=";dd;" D7=";mo;" D6=";yy;" D2=";tc
1140 IF hh=0 AND mm=0 AND ss=0 AND dd=0 THEN PRINT "ALL ZERO - not answering, or never set"
1150 IF dd>31 OR mo>12 OR hh>23 THEN PRINT "OUT OF RANGE - check 'T' on the USB console"
1160 RETURN
2000 REM -- &DB takes hour, minute, second
2010 PRINT
2020 INPUT "hour  (0-23)";h
2030 INPUT "minute(0-59)";m
2040 INPUT "second(0-59)";s
2050 IF h<0 OR h>23 OR m<0 OR m>59 OR s<0 OR s>59 THEN PRINT "out of range":GOTO 2020
2060 OUT &FBEE,&DB:OUT &FBEE,h:OUT &FBEE,m:OUT &FBEE,s
2070 FOR t=1 TO 200:NEXT
2080 PRINT "set."
2090 RETURN
3000 REM -- &DA takes weekday, date, month, year
3010 PRINT
3020 INPUT "weekday (1-7)";w
3030 INPUT "day     (1-31)";d
3040 INPUT "month   (1-12)";o
3050 INPUT "year    (0-99, 26 = 2026)";y
3060 IF w<1 OR w>7 OR d<1 OR d>31 OR o<1 OR o>12 OR y<0 OR y>99 THEN PRINT "out of range":GOTO 3020
3070 OUT &FBEE,&DA:OUT &FBEE,w:OUT &FBEE,d:OUT &FBEE,o:OUT &FBEE,y
3080 FOR t=1 TO 200:NEXT
3090 PRINT "set."
3100 RETURN
