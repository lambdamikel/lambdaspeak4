10 REM LambdaSpeak AI -- PlayCity and DECtalk at the same time
20 REM
30 REM The card has ONE audio output and four things feeding it: DECtalk,
40 REM the SP0256, LambdaDrum and PlayCity. They are summed sample by
50 REM sample, so they play TOGETHER. Nothing is switched between.
60 REM
70 REM Two things make this program possible.
80 REM
90 REM SAY DOES NOT WAIT. It hands the line to the card and returns at
100 REM once, and the card speaks on its own second core. So BASIC keeps
110 REM running and can play notes while the words are still coming out.
115 REM (SPO, the SP0256 voice, is not like this -- it waits. See
116 REM PCSPO.BAS, which is the same idea built around that.)
120 REM
130 REM A PLAYCITY NOTE SUSTAINS. The chips hold what they were last
140 REM told, so a chord costs three writes and then nothing at all. It
150 REM carries on under the speech for free.
160 REM
170 REM Note that PLAYCITY is not a mode. The card answers &F8xx
180 REM whatever mode it is in, so the music does not care that the card
190 REM is in DECtalk mode for the speech.
200 REM
210 REM HEADROOM IS THE CATCH. Each source on its own very nearly fills
220 REM the mixer's range, and the sum is clipped at the top. Music at
230 REM amplitude 13 under speech crackles on the loud syllables; at 8
240 REM both are clean. Option 4 plays the same line both ways.
250 REM
260 MODE 1
270 |PLAYCITY,1
280 |PCCLOCK,1
290 |DECTALK
300 PRINT "LambdaSpeak AI -- PlayCity and DECtalk":PRINT
310 PRINT "1  the welcome, over an arpeggio"
320 PRINT "2  speech over a held chord"
330 PRINT "3  six channels under a longer line"
340 PRINT "4  headroom: loud music, then quiet"
350 PRINT "5  |PCINFO"
360 PRINT "q  quit":PRINT
370 PRINT "q or 1 to 5 ? ";
380 k$=INKEY$:IF k$="" THEN 380
390 IF k$="q" THEN GOTO 900
400 IF k$="1" THEN PRINT:GOSUB 1000:GOTO 370
410 IF k$="2" THEN PRINT:GOSUB 2000:GOTO 370
420 IF k$="3" THEN PRINT:GOSUB 3000:GOTO 370
430 IF k$="4" THEN PRINT:GOSUB 4000:GOTO 370
440 IF k$="5" THEN PRINT:GOSUB 5000:GOTO 370
450 PRINT "not that one"
460 GOTO 370
900 |PCOFF
910 PRINT:PRINT "Silenced. |PLAYCITY,0 stops the emulation itself."
920 END
1000 REM -- the welcome: speech and music, both at once
1010 PRINT "speaking and playing together"
1020 s$="Welcome to Lambda Speak A I. This is the Play City emulation.":|SAY,@s$
1030 REM SAY has already come back. The card is talking NOW, and
1040 REM everything below runs while it does.
1050 FOR r=1 TO 5
1060 RESTORE 1900
1070 FOR i=1 TO 6
1080 READ n
1090 |PCNOTE,0,0,n,8
1100 FOR t=1 TO 100:NEXT
1110 NEXT
1120 NEXT
1130 |PCOFF
1140 RETURN
1900 DATA 239,190,159,119,159,190
2000 REM -- a chord, which needs PCREG: PCNOTE enables ONE channel and
2010 REM    silences the other two, so three of them is not a chord.
2020 PRINT "C major held under the speech"
2030 |PCREG,0,7,&38
2040 |PCREG,0,0,239:|PCREG,0,1,0:|PCREG,0,8,7
2050 |PCREG,0,2,190:|PCREG,0,3,0:|PCREG,0,9,7
2060 |PCREG,0,4,159:|PCREG,0,5,0:|PCREG,0,10,7
2070 s$="The chord is holding by itself. It costs the card nothing.":|SAY,@s$
2080 FOR t=1 TO 6000:NEXT
2090 |PCOFF
2100 RETURN
3000 REM -- both chips: a bass line on the right, an arpeggio on the left
3010 PRINT "six channels, and a sentence over them"
3020 |PCREG,1,7,&3E
3030 |PCREG,1,0,239:|PCREG,1,1,1:|PCREG,1,8,9
3040 s$="Six more channels, two sound chips, emulated in the card.":|SAY,@s$
3050 FOR r=1 TO 5
3060 RESTORE 3900
3070 FOR i=1 TO 8
3080 READ n
3090 |PCNOTE,0,0,n,7
3100 FOR t=1 TO 80:NEXT
3110 NEXT
3120 NEXT
3130 |PCOFF
3140 RETURN
3900 DATA 239,213,190,179,159,142,127,119
4000 REM -- the headroom demonstration
4010 PRINT "first at amplitude 13 -- listen for crackle"
4020 s$="The music is too loud for the mixer to hold both of us.":|SAY,@s$
4030 GOSUB 4500
4040 |PCOFF
4050 PRINT "and the same line at amplitude 8"
4060 s$="The music is too loud for the mixer to hold both of us.":|SAY,@s$
4070 v=8:GOSUB 4520
4080 |PCOFF
4090 RETURN
4500 v=13
4520 FOR r=1 TO 4
4530 RESTORE 3900
4540 FOR i=1 TO 8
4550 READ n
4560 |PCNOTE,0,0,n,v
4570 FOR t=1 TO 80:NEXT
4580 NEXT
4590 NEXT
4600 RETURN
5000 |PCINFO
5010 PRINT "(clock 1 is the CPC; F means still at the power-up clock)"
5020 RETURN
