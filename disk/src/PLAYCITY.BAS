10 REM LambdaSpeak AI -- PlayCity, six more AY channels
20 REM
30 REM PlayCity is two extra sound chips, left and right, three tone
40 REM channels each. The card emulates both and mixes them into its own
50 REM audio output, so they come out of the card and NOT the CPC's
60 REM speaker -- turn the card's volume up, not the computer's.
70 REM
80 REM THE CLOCK IS THE THING TO KNOW. Real PlayCity hardware powers up
90 REM with its chips at 2 MHz, which is an Atari ST, not a CPC: every
100 REM note comes out an octave high. Software that wants CPC pitch
110 REM programs the clock down to 1 MHz first. |PCCLOCK,1 does that,
120 REM and option 1 below lets you hear the difference.
130 REM
140 REM Periods are the same numbers the CPC's own SOUND command takes,
150 REM so 239 is middle C once the clock is right.
160 REM
170 REM None of this is needed to play an Arkos tune: a replayer writes
180 REM the chips directly and never calls an RSX. These commands are for
190 REM trying it by hand, and for turning the emulation OFF if you ever
200 REM put real PlayCity hardware in the expansion chain -- &F8xx is a
210 REM shared range and two cards must not both answer.
220 MODE 1
230 |PLAYCITY,1
240 |PCCLOCK,1
250 PRINT "LambdaSpeak AI -- PlayCity":PRINT
260 PRINT "1  the clock: CPC against Atari ST"
270 PRINT "2  a chord, three channels at once"
280 PRINT "3  both chips, six channels"
290 PRINT "4  a scale"
300 PRINT "5  |PCINFO -- what it is doing"
310 PRINT "6  switch the emulation off, then on"
320 PRINT "q  quit":PRINT
330 PRINT "q or 1 to 6 ? ";
340 k$=INKEY$:IF k$="" THEN 340
350 IF k$="q" THEN GOTO 900
360 IF k$="1" THEN PRINT:GOSUB 1000:GOTO 330
370 IF k$="2" THEN PRINT:GOSUB 2000:GOTO 330
380 IF k$="3" THEN PRINT:GOSUB 3000:GOTO 330
390 IF k$="4" THEN PRINT:GOSUB 4000:GOTO 330
400 IF k$="5" THEN PRINT:GOSUB 5000:GOTO 330
410 IF k$="6" THEN PRINT:GOSUB 6000:GOTO 330
420 REM Answer every key -- a menu that silently loops looks like a
430 REM machine that has stopped listening.
440 PRINT "not that one"
450 GOTO 330
900 |PCOFF
910 PRINT:PRINT "Silenced. The emulation is still on; |PLAYCITY,0 stops it."
920 END
1000 REM -- the clock, which is the whole PlayCity gotcha
1010 PRINT "middle C at the CPC clock (|PCCLOCK,1)"
1020 |PCCLOCK,1
1030 |PCNOTE,0,0,239,13:GOSUB 8000
1040 |PCOFF
1050 PRINT "the SAME period at the 2 MHz power-up clock:"
1060 PRINT "an octave high -- this is the Atari ST sound"
1070 |PCCLOCK,0
1080 |PCNOTE,0,0,239,13:GOSUB 8000
1090 |PCOFF
1100 PRINT "and back to the CPC clock"
1110 |PCCLOCK,1
1120 |PCNOTE,0,0,239,13:GOSUB 8000
1130 |PCOFF
1140 RETURN
2000 REM -- three channels of one chip
2010 PRINT "C major on the left chip: 239, 190, 159"
2020 |PCCLOCK,1
2030 |PCREG,0,7,&38:REM all three tones on, noise off
2040 |PCREG,0,0,239:|PCREG,0,1,0:|PCREG,0,8,13
2050 |PCREG,0,2,190:|PCREG,0,3,0:|PCREG,0,9,13
2060 |PCREG,0,4,159:|PCREG,0,5,0:|PCREG,0,10,13
2070 GOSUB 8000:GOSUB 8000
2080 |PCOFF
2090 RETURN
3000 REM -- both chips: the six channels PlayCity is for
3010 PRINT "six notes, left chip and right chip together"
3020 |PCCLOCK,1
3030 |PCREG,0,7,&38:|PCREG,1,7,&38
3040 |PCREG,0,0,239:|PCREG,0,1,0:|PCREG,0,8,12
3050 |PCREG,0,2,190:|PCREG,0,3,0:|PCREG,0,9,12
3060 |PCREG,0,4,159:|PCREG,0,5,0:|PCREG,0,10,12
3070 |PCREG,1,0,119:|PCREG,1,1,0:|PCREG,1,8,10
3080 |PCREG,1,2,95: |PCREG,1,3,0:|PCREG,1,9,10
3090 |PCREG,1,4,80: |PCREG,1,5,0:|PCREG,1,10,10
3100 GOSUB 8000:GOSUB 8000
3110 |PCOFF
3120 RETURN
4000 REM -- a scale, to hear that the pitch is right
4010 PRINT "C major scale, left chip channel 0"
4020 |PCCLOCK,1
4030 RESTORE 4100
4040 FOR i=1 TO 8
4050 READ n
4060 |PCNOTE,0,0,n,13
4070 FOR t=1 TO 400:NEXT
4080 NEXT
4085 |PCOFF
4090 RETURN
4100 DATA 239,213,190,179,159,142,127,119
5000 REM -- the display
5010 |PCINFO
5020 PRINT "(clock 1 is the CPC; F means it is still at 2 MHz)"
5030 RETURN
6000 REM -- off and on. With the emulation off the card ignores the
6010 REM    PlayCity ports entirely, which is what you want if real
6020 REM    hardware is in the chain answering them.
6030 PRINT "|PLAYCITY,0 -- now a note should be silent"
6040 |PLAYCITY,0
6050 |PCNOTE,0,0,239,13:GOSUB 8000
6060 |PCINFO
6070 PRINT "|PLAYCITY,1 -- and now it sounds again"
6080 |PLAYCITY,1
6090 |PCCLOCK,1
6100 |PCNOTE,0,0,239,13:GOSUB 8000
6110 |PCOFF
6120 |PCINFO
6130 RETURN
8000 FOR t=1 TO 900:NEXT:RETURN
