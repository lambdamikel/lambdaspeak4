10 REM LambdaSpeak AI -- the |HIT drum RSXs
20 REM
30 REM Needs LSAI.ROM in one of the card's slots, and a kit in the
40 REM sample store. The card can synthesise its own: press 'k' on
50 REM the USB console. That lays down
60 REM
70 REM   kick p1+6  snare p8+5  hat p16+2  tom p20+7  tone p32+13
80 REM
90 REM and a note-mode table of two entries, 1 = tone, 2 = kick.
100 REM
110 REM A hit is four parameters and NONE of them may be 0 -- zero is
120 REM the separator in the wire protocol, so a 0 makes the parser
130 REM wait rather than fire. What the last three mean depends on
140 REM the mode: sample/note/velocity in note mode, and
150 REM page/pages/rate in the other two.
160 MODE 2
170 PRINT "LambdaSpeak AI -- |HIT":PRINT
180 PRINT "1  note mode, |DRUM"
190 PRINT "2  rate mode, |DRUMHZ"
200 PRINT "3  a beat"
210 PRINT "4  legacy mode, |DRUMOLD"
220 PRINT "5  an allophone from channel 8"
230 PRINT "q  quit":PRINT
240 a$=INKEY$:IF a$="" THEN 240
250 IF a$="q" THEN GOTO 900
260 IF a$="1" THEN GOSUB 1000
270 IF a$="2" THEN GOSUB 2000
280 IF a$="3" THEN GOSUB 3000
290 IF a$="4" THEN GOSUB 4000
300 IF a$="5" THEN GOSUB 5000
310 GOTO 240
900 |RESET
910 PRINT:PRINT "Back to the power-up mode."
920 END
1000 REM -- note mode: sample, note, velocity
1010 PRINT:PRINT "|DRUM,8 -- sample, note, velocity"
1020 |DRUM,8
1030 PRINT "  voice 1, sample 1 (tone), C4"
1040 |HIT,1,1,60,100:GOSUB 8000
1050 PRINT "  voice 2, sample 2 (kick)"
1060 |HIT,2,2,60,100:GOSUB 8000
1070 PRINT "  the tone an octave up, then down"
1080 |HIT,1,1,72,120:GOSUB 8000
1090 |HIT,1,1,48,80:GOSUB 8000
1100 RETURN
2000 REM -- rate mode: page, pages, rate/125
2010 PRINT:PRINT "|DRUMHZ,4 -- page, pages, rate/125"
2020 PRINT "  the kit is 16 kHz, so 128 is its own pitch"
2030 |DRUMHZ,4
2040 PRINT "  kick, snare, hat"
2050 |HIT,1,1,6,128:GOSUB 8000
2060 |HIT,2,8,5,128:GOSUB 8000
2070 |HIT,3,16,2,128:GOSUB 8000
2080 PRINT "  tom at half rate -- an octave down"
2090 |HIT,4,20,7,64:GOSUB 8000
2100 RETURN
3000 REM -- a beat, four bars of it
3010 PRINT:PRINT "|DRUMHZ,4 -- kick, hat, snare, hat"
3020 |DRUMHZ,4
3030 FOR b=1 TO 4
3040 |HIT,1,1,6,128:GOSUB 8010
3050 |HIT,3,16,2,128:GOSUB 8010
3060 |HIT,2,8,5,128:GOSUB 8010
3070 |HIT,3,16,2,128:GOSUB 8010
3080 NEXT b
3090 RETURN
4000 REM -- legacy mode, LambdaSpeak 3's own: page, pages, speed
4010 PRINT:PRINT "|DRUMOLD,4 -- page, pages, speed"
4020 |DRUMOLD,4
4030 |HIT,1,1,6,1:GOSUB 8000
4040 |HIT,2,8,5,1:GOSUB 8000
4050 RETURN
5000 REM -- channel 8 fires an SP0256 allophone instead of a voice,
5010 REM    and the allophone is the SECOND parameter. Only in the
5020 REM    four-channel modes: note mode has eight real voices.
5030 PRINT:PRINT "|DRUMHZ,4 then channel 8 -- allophone 7 is EH"
5040 |DRUMHZ,4
5050 |HIT,8,7,1,1:GOSUB 8000
5060 PRINT "  and allophone 27, HH1"
5070 |HIT,8,27,1,1:GOSUB 8000
5080 RETURN
8000 FOR t=1 TO 250:NEXT:RETURN
8010 FOR t=1 TO 110:NEXT:RETURN
