10 REM LambdaSpeak AI -- |SPSCREEN: the card reads the screen aloud
20 REM
30 REM The point is retrofitting speech to a program you are not going to
40 REM modify. Let it print as it always did, then read the part of the
50 REM screen that matters. No patching of text output routines, no source.
60 REM
70 REM |SPSCREEN               the whole screen, width from the current mode
80 REM |SPSCREEN,x1,y1,x2,y2   that window, 1-based and inclusive, which is
90 REM                        the same coordinates LOCATE uses
100 REM
110 REM It reads with TXT RD CHAR, so it sees what is ON the screen rather
120 REM than what was printed -- anything another ROM or the firmware drew
130 REM included. Trailing spaces go, and a row of nothing but spaces ends
140 REM the utterance instead of being spoken, so a blank line becomes a
150 REM pause. |STOP cuts it off mid-sentence at any point.
160 MODE 1
170 PRINT "LambdaSpeak AI -- screen reader":PRINT
180 PRINT "1  read this whole screen"
190 PRINT "2  read one line of it"
200 PRINT "3  read a box"
210 PRINT "4  the retrofit: a program that cannot speak, read aloud"
220 PRINT "q  quit":PRINT
230 k$=INKEY$:IF k$="" THEN 230
240 IF k$="q" THEN END
250 IF k$="1" THEN |SPSCREEN
260 IF k$="2" THEN GOSUB 1000
270 IF k$="3" THEN GOSUB 2000
280 IF k$="4" THEN GOSUB 3000
290 GOTO 230
1000 REM -- one line. Row 17 is the line below this one.
1010 LOCATE 1,17:PRINT "This is row seventeen, and only row seventeen.   ";
1020 |SPSCREEN,1,17,40,17
1030 RETURN
2000 REM -- a box, which is where the four arguments earn their keep
2010 FOR y=19 TO 22:LOCATE 1,y:PRINT STRING$(40," ");:NEXT
2020 LOCATE 5,19:PRINT "inside the box"
2030 LOCATE 5,20:PRINT "four rows of it"
2040 LOCATE 5,21:PRINT "and nothing outside"
2050 LOCATE 30,20:PRINT "OUTSIDE"
2060 |SPSCREEN,5,19,25,21
2070 LOCATE 1,24:PRINT "It should not have said OUTSIDE.";
2080 RETURN
3000 REM -- the retrofit. Imagine lines 3030-3080 are somebody else's
3010 REM    program, printing as it always has, with no idea a card is
3020 REM    listening. Lines 3090 onward are all it takes.
3030 MODE 1
3040 PRINT "ADVENTURE":PRINT
3050 PRINT "You are in a maze of twisty little"
3060 PRINT "passages, all alike. There is a brass"
3070 PRINT "lantern here."
3080 PRINT:PRINT "Exits: north, west"
3090 REM -- and this is the whole of the retrofit
3100 |SPSCREEN
3110 PRINT:PRINT "Press a key.";
3120 CALL &BB18
3130 MODE 1
3140 PRINT "Note the pause where the blank line was.":PRINT
3150 RETURN
