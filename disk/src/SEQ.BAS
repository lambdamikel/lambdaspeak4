10 REM LambdaDrum BASIC Sequencer v2
20 REM (C) 2019 by LambdaMikel, ported to LambdaSpeak AI 2026
30 REM
40 REM Sixteen steps, eleven drum tracks and one SP0256 track. The drum
50 REM tracks send the legacy quadruple; the SP0256 track uses channel 8,
60 REM which in a four-channel mode means "speak this allophone" and takes
70 REM it where a page number would go.
80 MODE 1:PEN 1
90 PRINT "LambdaDrum BASIC Sequencer v2"
100 PRINT "(C) 2019 by LambdaMikel":PRINT
110 PRINT "Initializing..."
120 OUT &FBEE,255
130 FOR i=1 TO 2000:NEXT
140 OUT &FBEE,&FD : REM four channels, legacy mode
150 FOR i=1 TO 2000:NEXT
160 DIM pat(11,15),nm$(11),v(11),l(11),c(11)
170 REM the kit, as tools/kitloader.py lays it out
180 v(0)=1:l(0)=8:nm$(0)="Bass Drum"
190 v(1)=9:l(1)=12:nm$(1)="Snare"
200 v(2)=35:l(2)=5:nm$(2)="HiHat Closed"
210 v(3)=40:l(3)=12:nm$(3)="HiHat Open"
220 v(4)=21:l(4)=12:nm$(4)="Clap"
230 v(5)=33:l(5)=2:nm$(5)="Finger"
240 v(6)=82:l(6)=34:nm$(6)="Ride"
250 v(7)=116:l(7)=44:nm$(7)="Crash"
260 v(8)=62:l(8)=10:nm$(8)="Lowest Tom"
270 v(9)=52:l(9)=10:nm$(9)="Low Tom"
280 v(10)=72:l(10)=10:nm$(10)="Mid Tom"
290 nm$(11)="SP0256-AL2"
300 REM which of the four channels each voice gets, so a long one is not
310 REM cut off by the next hit on the same channel
320 c(0)=1:c(1)=2:c(2)=3:c(3)=3:c(4)=2:c(5)=2
330 c(6)=4:c(7)=4:c(8)=3:c(9)=3:c(10)=3
340 REM a bar to start from
350 a$="x..xx...x...x.x."
360 FOR j=1 TO 16:IF MID$(a$,j,1)="x" THEN pat(0,j-1)=1
370 NEXT
380 CLS
390 PEN 3:LOCATE 1,6:PRINT ":===:===:===:==="
400 FOR i=0 TO 11:PEN 3:LOCATE 20,8+i:PRINT nm$(i):NEXT
410 FOR i=0 TO 11:FOR j=0 TO 15
420 PEN 2:LOCATE 1+j,8+i:IF pat(i,j)=0 THEN PRINT "." ELSE PRINT "x"
430 NEXT:NEXT
440 cnt=0:lc=15:x=0:lx=0
450 p=15:s=10
460 GOSUB 1000
470 PEN 1:LOCATE 1,24:PRINT "<SPACE> start/stop, cursor keys to edit."
480 go=0
490 REM main loop
500 a$=INKEY$:IF a$="" THEN 500
510 a=ASC(a$)
520 IF a<>32 THEN 560
530 go=1-go
540 IF go THEN EVERY p GOSUB 700 ELSE EVERY 0 GOSUB 700
550 GOTO 500
560 IF a=224 THEN DI:pat(x,cnt)=1-pat(x,cnt):GOSUB 900:EI:GOTO 500
570 IF a=240 THEN x=MAX(x-1,0):GOSUB 900:GOTO 500
580 IF a=241 THEN x=MIN(x+1,11):GOSUB 900:GOTO 500
590 IF a=242 THEN cnt=cnt-1:IF cnt=-1 THEN cnt=15
600 IF a=242 THEN GOSUB 900:GOTO 500
610 IF a=243 THEN cnt=cnt+1:IF cnt=16 THEN cnt=0
620 IF a=243 THEN GOSUB 900:GOTO 500
630 d=0
640 IF a=120 THEN s=MIN(255,s+1):d=1
650 IF a=122 THEN s=MAX(1,s-1):d=1
660 IF a=46 THEN p=MIN(255,p+2):d=1:EVERY p GOSUB 700
670 IF a=44 THEN p=MAX(10,p-2):d=1:EVERY p GOSUB 700
680 IF d=1 THEN GOSUB 1000
690 GOTO 500
700 REM one step, from the EVERY interrupt
710 DI:GOSUB 900
720 FOR t=0 TO 11
730 IF pat(t,cnt)=0 THEN 790
740 IF t<11 THEN 770
750 REM channel 8 speaks: the allophone goes where the page would
760 OUT &FBEE,0:OUT &FBEE,8:OUT &FBEE,0:OUT &FBEE,ROUND(RND(1)*62)+1:OUT &FBEE,0:OUT &FBEE,1:OUT &FBEE,0:OUT &FBEE,1:GOTO 790
770 REM 0,channel 0,page 0,pages 0,speed -- every parameter after a 0
780 OUT &FBEE,0:OUT &FBEE,c(t):OUT &FBEE,0:OUT &FBEE,v(t):OUT &FBEE,0:OUT &FBEE,l(t):OUT &FBEE,0:OUT &FBEE,s
790 NEXT t
800 cnt=cnt+1:IF cnt=16 THEN cnt=0
810 EI:RETURN
900 REM move the cursor, leaving the old cell as it was
910 DI
920 PEN 1:LOCATE 1+cnt,8+x
930 IF pat(x,cnt)=0 THEN PRINT "." ELSE PRINT "X"
940 IF lx=x AND lc=cnt THEN 970
950 PEN 2:LOCATE 1+lc,8+lx
960 IF pat(lx,lc)=0 THEN PRINT "." ELSE PRINT "x"
970 lc=cnt:lx=x
980 EI:RETURN
1000 REM the two settings
1010 DI
1020 PEN 1:LOCATE 1,22:PRINT "PCM rate <z>,<x> ";s;"   "
1030 PEN 1:LOCATE 1,23:PRINT "Speed    <,>,<.> ";p;"   "
1040 EI:RETURN
