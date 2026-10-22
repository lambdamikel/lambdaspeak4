10 REM LambdaSpeak AI -- does the MP3 module answer?
20 REM
30 REM Asks the YX5300 for its status, volume and
40 REM current song, then reads the receive buffer
50 REM back. This is the other half of serial mode:
60 REM &FF 3 gives the number of bytes waiting and
70 REM &FF 9 hands them over one at a time.
80 REM
90 REM Each of those answers with a sequence, not a
100 REM single byte: the value, then 0, then READY.
110 REM One INP(&FBEE) per step -- the read is what
120 REM advances it, so do not skip any.
130 REM
140 REM FAIR WARNING: on the module fitted here this
150 REM prints 0 bytes every time. It obeys every
160 REM command and transmits nothing at all, to
170 REM queries and to feedback-enabled commands
180 REM alike. Its TX pin is decorative. That is the
190 REM module, not the card -- which is exactly what
200 REM this program is for: it tells the two apart.
210 MODE 2
220 PRINT "MP3 module -- query test"
230 PRINT
240 OUT &FBEE,&F1:WAIT &FBEE,16
250 OUT &FBEE,255:OUT &FBEE,30:WAIT &FBEE,16
260 OUT &FBEE,2:WAIT &FBEE,16
270 FOR k=1 TO 3
280 READ cmd$,cmd
290 OUT &FBEE,255:OUT &FBEE,6:WAIT &FBEE,16
300 a=cmd:b=0:c=0:GOSUB 1000
310 FOR w=1 TO 2000:NEXT
320 GOSUB 1200
330 PRINT cmd$;" -> ";n;" bytes:";
340 IF n=0 THEN PRINT " nothing":GOTO 390
350 FOR w=1 TO n
360 GOSUB 1300
370 PRINT " ";HEX$(v,2);
380 NEXT:PRINT
390 NEXT
400 PRINT
410 PRINT "Done. Any key to leave serial mode."
420 a$=INKEY$:IF a$="" THEN 420
430 OUT &FBEE,255:OUT &FBEE,20
440 END
450 DATA "status",&42,"volume",&43,"song",&4C
1000 REM -- send one frame
1010 OUT &FBEE,&7E
1020 OUT &FBEE,&FF:OUT &FBEE,&FF
1030 OUT &FBEE,&6
1040 OUT &FBEE,a
1050 OUT &FBEE,&0
1060 OUT &FBEE,b
1070 OUT &FBEE,c
1080 OUT &FBEE,&EF
1090 OUT &FBEE,255:OUT &FBEE,2:WAIT &FBEE,16
1100 RETURN
1200 REM -- &FF 3: how many bytes are waiting
1210 OUT &FBEE,255:OUT &FBEE,3
1220 n=INP(&FBEE)
1230 d=INP(&FBEE)
1240 d=INP(&FBEE)
1250 RETURN
1300 REM -- &FF 9: the byte at the cursor, then step
1310 OUT &FBEE,255:OUT &FBEE,9
1320 v=INP(&FBEE)
1330 d=INP(&FBEE)
1340 d=INP(&FBEE)
1350 RETURN
