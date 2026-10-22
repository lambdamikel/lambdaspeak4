10 REM LambdaSpeak AI -- the DS3231 clock: read, speak, set
20 REM
30 REM Getters answer with a sequence: 0 while the card
40 REM works, the value, 255 as a sentinel, 0, then
50 REM READY. Poll and keep the value before the 255 --
60 REM see 1400. That is what LS3's RTC.BAS does, and
70 REM it is immune to a starved read serving 238.
80 REM
90 REM The getter bytes are NOT in the obvious order:
100 REM &D3 is hours, &D4 minutes, &D5 seconds.
110 MODE 2
120 OUT &FBEE,255:OUT &FBEE,20:OUT &FBEE,255
130 FOR t=1 TO 400:NEXT
140 OUT &FBEE,&EE
150 OUT &FBEE,&E4
151 REM &E4 selects the five-step getter protocol, the
152 REM one with the 255 sentinel. NOT &C7: see 1400.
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
1001 REM
1002 REM LS3's own routine, and the reason it is right:
1003 REM a getter answers with a SEQUENCE -- 0 while it
1004 REM works, the value, 255 as a sentinel, 0, then
1005 REM READY. So poll, keep the previous value, and
1006 REM stop when 255 arrives: the one before it is
1007 REM the answer. Self-synchronising, and immune to
1008 REM a starved read serving 238, which a single
1009 REM INP() after &C7 handshake mode was not.
1010 x=&D3:GOSUB 1400:hh=g
1011 x=&D4:GOSUB 1400:mm=g
1012 x=&D5:GOSUB 1400:ss=g
1013 x=&D9:GOSUB 1400:wd=g
1014 x=&D8:GOSUB 1400:dd=g
1015 x=&D7:GOSUB 1400:mo=g
1016 x=&D6:GOSUB 1400:yy=g
1017 x=&D2:GOSUB 1400:tc=g
1100 n9=hh:GOSUB 2500:q1$=v$
1101 n9=mm:GOSUB 2500:q2$=v$
1102 n9=ss:GOSUB 2500:q3$=v$
1103 PRINT "time   ";q1$;":";q2$;":";q3$
1104 n9=yy:GOSUB 2500:q1$=v$
1105 n9=mo:GOSUB 2500:q2$=v$
1106 n9=dd:GOSUB 2500:q3$=v$
1107 PRINT "date   20";q1$;"-";q2$;"-";q3$;
1108 PRINT "   weekday ";MID$(STR$(wd),2)
1120 PRINT "temp   ";MID$(STR$(tc),2);" C   (negatives read back as 0)"
1140 IF hh=0 AND mm=0 AND ss=0 AND dd=0 THEN PRINT "ALL ZERO - not answering, or never set"
1150 IF dd>31 OR mo>12 OR hh>23 THEN PRINT "OUT OF RANGE - compare with 'T' on the USB console"
1160 RETURN
1400 REM -- one getter. x = command in, g = value out
1401 REM
1402 REM A getter answers with a SEQUENCE: 0 while the
1403 REM card works, the value, 255 as a sentinel, then
1404 REM one more 0. So poll, keep the previous byte,
1405 REM and stop when 255 arrives -- the byte before
1406 REM it is the answer. Self-synchronising: it does
1407 REM not matter how many 0s come first, or how
1408 REM fast we read, or where we came in.
1409 REM
1410 REM This is LS3's routine, and it needed the CARD
1411 REM fixed rather than the program. The card used
1412 REM to step the sequence one byte per read out of
1413 REM its main loop, and INP in a tight loop outruns
1414 REM that: a starved read serves the port address,
1415 REM &EE, which prints as 238. The whole reply is
1416 REM queued ahead of the reader now, so there is
1417 REM nothing left to outrun.
1418 REM
1419 REM &C7 handshake mode is deliberately NOT used.
1420 REM One read per value cannot starve either, but
1421 REM the card fills the FIFO with copies and the
1422 REM leftovers are read by the NEXT getter -- so
1423 REM the values stop advancing, which looks exactly
1424 REM like a stopped clock.
1425 REM
1426 REM Line 1445 reads the trailing 0 as well, which
1427 REM finishes the sequence and leaves the card
1428 REM showing READY again.
1430 OUT &FBEE,x
1435 p=0:n=0
1440 g=INP(&FBEE)
1445 IF g=255 THEN g=p:z=INP(&FBEE):RETURN
1450 p=g:n=n+1:IF n<200 THEN 1440
1455 PRINT "getter &";HEX$(x,2);" sent no sentinel"
1456 g=-1
1460 RETURN
2000 REM -- &DB takes hour, minute, second
2001 REM Wait for READY between every byte, as LS3 does:
2002 REM while a setter is collecting parameters the
2003 REM card suspends normal command dispatch.
2010 PRINT
2020 INPUT "hour  (0-23)";h
2030 INPUT "minute(0-59)";m
2040 INPUT "second(0-59)";s
2050 IF h<0 OR h>23 OR m<0 OR m>59 OR s<0 OR s>59 THEN PRINT "out of range":GOTO 2020
2060 WAIT &FBEE,32:OUT &FBEE,&DB
2061 WAIT &FBEE,32:OUT &FBEE,h
2062 WAIT &FBEE,32:OUT &FBEE,m
2063 WAIT &FBEE,32:OUT &FBEE,s
2064 WAIT &FBEE,32
2080 PRINT "set."
2090 RETURN
2500 REM -- v$ = n9 as two zero-padded digits
2510 v$=MID$(STR$(n9),2)
2520 IF LEN(v$)<2 THEN v$="0"+v$
2530 RETURN
3000 REM -- &DA takes YEAR, MONTH, DATE, WEEKDAY,
3001 REM which is the order LS3's own RTC.BAS uses. Its
3002 REM README says this in the prose and the opposite
3003 REM in the command table; the program settles it.
3010 PRINT
3020 INPUT "year    (0-99, 26 = 2026)";y
3030 INPUT "month   (1-12)";o
3040 INPUT "day     (1-31)";d
3050 INPUT "weekday (1-7, 1 = Monday)";w
3060 IF w<1 OR w>7 OR d<1 OR d>31 OR o<1 OR o>12 OR y<0 OR y>99 THEN PRINT "out of range":GOTO 3020
3070 WAIT &FBEE,32:OUT &FBEE,&DA
3071 WAIT &FBEE,32:OUT &FBEE,y
3072 WAIT &FBEE,32:OUT &FBEE,o
3073 WAIT &FBEE,32:OUT &FBEE,d
3074 WAIT &FBEE,32:OUT &FBEE,w
3075 WAIT &FBEE,32
3090 PRINT "set."
3100 RETURN
