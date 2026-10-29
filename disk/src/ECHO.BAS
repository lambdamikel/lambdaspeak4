10 REM LambdaSpeak AI -- |ECHO: the LED bar as a live byte display
20 REM
30 REM |ECHO sends &C4, after which EVERY byte written to &FBEE lands on
40 REM the bar's bottom eight segments, until &FF takes you back out.
50 REM
60 REM That is the difference from |LED,n, which sets the bar once and
70 REM loses it at the next mode change: |ECHO holds whatever you last
80 REM wrote, indefinitely, at whatever speed you can write it. Pull the
90 REM bar out of its socket and those eight segments are a
100 REM general-purpose output port -- eight digital lines driven straight
110 REM from a BASIC OUT loop. See docs/leds.md.
120 REM
130 REM No |command works while echo mode is on, because every byte is
140 REM swallowed. OUT &FBEE,255 is the documented way out and the only
150 REM one; that is why the loops below stop at 254.
160 MODE 1
170 PRINT "LambdaSpeak AI -- |ECHO":PRINT
180 PRINT "1  count 0 to 254 in binary"
190 PRINT "2  random bytes"
200 PRINT "q  quit":PRINT
210 PRINT "Any key stops a run early.":PRINT
220 k$=INKEY$:IF k$="" THEN 220
230 IF k$="q" THEN END
240 IF k$="1" THEN GOSUB 1000
250 IF k$="2" THEN GOSUB 2000
260 GOTO 220
1000 REM -- a binary counter, which is unmistakable on the bar
1010 PRINT "counting ...";
1020 |ECHO
1030 FOR i=0 TO 254
1040 OUT &FBEE,i
1050 FOR t=1 TO 25:NEXT
1060 IF INKEY$<>"" THEN i=254
1070 NEXT
1080 OUT &FBEE,255
1090 PRINT " back to the power-up mode."
1100 RETURN
2000 REM -- random, so it reads as eight independent lines rather than
2010 REM    one number going up
2020 PRINT "random ...";
2030 |ECHO
2040 FOR i=1 TO 200
2050 OUT &FBEE,INT(RND*255)
2060 FOR t=1 TO 60:NEXT
2070 IF INKEY$<>"" THEN i=200
2080 NEXT
2090 OUT &FBEE,255
2100 PRINT " back to the power-up mode."
2110 RETURN
