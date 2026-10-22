10 REM LambdaSpeak AI -- MIDI out, the LambdaSpeak 3 way
20 REM Serial mode at baud index 6 = 31250. This is LS3's own
30 REM MIDI.BAS, unchanged: it is the compatibility test.
40 MODE 2
50 PRINT "MIDI OUT via serial mode (&F1)"
60 PRINT
70 OUT &FBEE,&F1
80 WAIT &FBEE,16
90 OUT &FBEE,255:OUT &FBEE,30
100 WAIT &FBEE,16
110 OUT &FBEE,6
120 WAIT &FBEE,16
130 OUT &FBEE,255:OUT &FBEE,16
140 WAIT &FBEE,16
150 PRINT "31250 baud, direct mode. READY is 16."
160 PRINT
170 PRINT "Any key plays a note. ESC to stop."
180 i=1:v=127
190 a$=INKEY$:IF a$="" THEN 190
200 p=36+INT(RND(1)*48)
210 OUT &FBEE,&90+i:OUT &FBEE,p:OUT &FBEE,v
220 FOR t=1 TO 200:NEXT
230 OUT &FBEE,&80+i:OUT &FBEE,p:OUT &FBEE,0
240 PRINT "note";p
250 GOTO 190
