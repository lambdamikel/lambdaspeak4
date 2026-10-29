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
160 GOSUB 9000
170 k$=INKEY$:IF k$="" THEN 170
180 IF k$="q" THEN END
190 IF k$="1" THEN GOSUB 1000
200 IF k$="2" THEN GOSUB 2000
210 IF k$="3" THEN GOSUB 3000
220 IF k$="4" THEN GOSUB 4000
230 IF k$="s" THEN |STOP
240 GOTO 170
1000 REM -- the whole screen, menu and all
1010 |SPSCREEN
1020 RETURN
2000 REM -- one line. Row 17 is kept clear by the menu for this.
2010 LOCATE 1,17:PRINT SPACE$(39);
2020 LOCATE 1,17:PRINT "Row seventeen, and only row seventeen.";
2030 |SPSCREEN,1,17,40,17
2040 RETURN
3000 REM -- a box, which is where the four arguments earn their keep
3010 FOR y=19 TO 22:LOCATE 1,y:PRINT SPACE$(39);:NEXT
3020 LOCATE 5,19:PRINT "inside the box";
3030 LOCATE 5,20:PRINT "four rows of it";
3040 LOCATE 5,21:PRINT "and nothing outside";
3050 LOCATE 30,20:PRINT "OUTSIDE";
3060 |SPSCREEN,5,19,25,21
3070 LOCATE 1,24:PRINT "It should not have said OUTSIDE.";
3080 RETURN
4000 REM -- the retrofit. Lines 4030-4080 are somebody else's program,
4010 REM    printing as it always has, with no idea a card is listening.
4020 REM    Line 4100 is the whole of the change.
4030 MODE 1
4040 PRINT "ADVENTURE":PRINT
4050 PRINT "You are in a maze of twisty little"
4060 PRINT "passages, all alike."
4070 PRINT "There is a brass lantern here."
4080 PRINT:PRINT "Exits: north, west"
4090 REM -- and this is the retrofit
4100 |SPSCREEN
4110 LOCATE 1,22:PRINT "Note the pause where the blank line is."
4120 PRINT "Press a key.";
4130 CALL &BB18
4140 GOSUB 9000
4150 RETURN
9000 REM -- the menu, redrawn after anything that clears the screen
9010 MODE 1
9020 PRINT "LambdaSpeak AI -- screen reader":PRINT
9030 PRINT "1  read this whole screen"
9040 PRINT "2  read one line of it"
9050 PRINT "3  read a box"
9060 PRINT "4  the retrofit: a program that cannot"
9070 PRINT "   speak, read aloud"
9080 PRINT "s  stop speaking"
9090 PRINT "q  quit"
9100 RETURN
