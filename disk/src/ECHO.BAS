10 REM LambdaSpeak AI -- |LSECHO: the LED bar as a live byte display
20 REM
30 REM |LSECHO sends &C4, after which EVERY byte written to &FBEE lands on
40 REM the bar's bottom eight segments, until &FF takes you back out.
50 REM
60 REM That is the difference from |LED,n, which sets the bar once and
70 REM loses it at the next mode change: |LSECHO holds whatever you last
80 REM wrote, indefinitely, at whatever speed you can write it. Pull the
90 REM bar out of its socket and those eight segments are a
100 REM general-purpose output port -- eight digital lines driven straight
110 REM from a BASIC OUT loop. See docs/leds.md.
120 REM
130 REM No |command works while echo mode is on, because every byte is
140 REM swallowed. OUT &FBEE,255 is the documented way out and the only
150 REM one; that is why the loops below stop at 254.
160 MODE 1
170 PRINT "LambdaSpeak AI -- |LSECHO":PRINT
180 PRINT "1  count 0 to 254 in binary"
190 PRINT "2  random bytes"
200 PRINT "q  quit":PRINT
210 PRINT "Any key stops a run early.":PRINT
220 PRINT "q, 1 or 2 ? ";
230 k$=INKEY$:IF k$="" THEN 230
240 IF k$="q" THEN PRINT "quit":END
250 IF k$="1" THEN PRINT:GOSUB 1000:GOTO 220
260 IF k$="2" THEN PRINT:GOSUB 2000:GOTO 220
270 REM Anything else says so rather than looking like a freeze. The old
280 REM version just went back to the poll, which is what every other menu
290 REM on this disc does -- but this is the one program that tells you to
300 REM press any key to stop a run, so you arrive back here with your
310 REM fingers already on the wrong keys and it ate them in silence.
320 PRINT "not that one"
330 GOTO 220
1000 REM -- a binary counter, which is unmistakable on the bar
1010 PRINT "counting 0 to 254 ";
1020 |LSECHO
1030 FOR i=0 TO 254
1040 OUT &FBEE,i
1050 FOR t=1 TO 25:NEXT
1055 IF i MOD 16=0 THEN PRINT ".";
1060 IF INKEY$<>"" THEN i=254
1070 NEXT
1080 OUT &FBEE,255
1090 PRINT " done, back to the power-up mode."
1100 RETURN
2000 REM -- random, so it reads as eight independent lines rather than
2010 REM    one number going up
2020 REM
2030 REM The dots matter. The first version ran 200 bytes with a delay of
2040 REM FOR t=1 TO 60, which measured 75 ms a byte on the card's own bus
2050 REM trace -- fifteen seconds in which the only thing moving was the
2060 REM LED bar, so it looked exactly like a freeze. It was not: the
2070 REM trace shows echo mode holding the whole way through, including
2080 REM over an &EE and an &F1 that went to the bar and not the
2090 REM dispatch. Shorter, and it says how far it has got.
2100 PRINT "random ";
2110 |LSECHO
2120 FOR i=1 TO 160
2130 OUT &FBEE,INT(RND*255)
2140 FOR t=1 TO 12:NEXT
2150 IF i MOD 10=0 THEN PRINT ".";
2160 IF INKEY$<>"" THEN i=160
2170 NEXT
2180 OUT &FBEE,255
2190 PRINT " done, back to the power-up mode."
2200 RETURN
