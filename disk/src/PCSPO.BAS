10 REM LambdaSpeak AI -- PlayCity and the SP0256 voice at the same time
20 REM
30 REM The companion to PCDTALK.BAS. Same mixer, same six channels, but
40 REM the words come out of the SP0256 emulation -- the 1985 chip -- and
50 REM that changes how the program has to be written.
60 REM
70 REM SPO IS NOT SAY, and what it does was an open question until the
80 REM card answered it: SPO RETURNS BEFORE THE WORD IS SPOKEN. Its
90 REM waitidle gives up as soon as the status bit reads ready, which in
100 REM SSA-1 mode is almost at once, so BASIC runs on while the card is
110 REM still talking.
112 REM
114 REM That is good news -- notes CAN move during the words -- but it
116 REM means BASIC has to pace them itself. The first version let the
118 REM loop set its own speed and the whole arpeggio was over while the
120 REM speech was still going. So a step waits in TWO parts: nd with
122 REM the note sounding, ng with it silent -- else the note drones.
130 REM   * set the music up FIRST and let it sustain. The chips hold
140 REM     their note with no help from anyone, so a chord carries on
150 REM     underneath the speech for nothing. Option 1.
160 REM
170 REM   * to make the music MOVE, step the note on a delay of your own
180 REM     and queue a word at each step. Options 2, 3 and 5.
190 REM
200 REM SPO is the card's own letter-to-sound: give it English, it picks
210 REM the allophones. Option 4 feeds allophone numbers straight to the
220 REM chip instead, the way HELLO.BAS and a 1985 driver do it.
230 REM
240 REM Amplitude 7 or 8 for the music. Both the SP0256 and PlayCity peak
250 REM near the top of the mixer's range on their own, and the sum is
260 REM clipped -- see option 5.
270 REM
280 MODE 1
290 |PLAYCITY,1
300 |PCCLOCK,1
310 |SSA1
315 nd=900:ng=500:REM 2600 in one piece rang on and pushed the words
316 REM too far apart. SPO queues, so speech may outlast its step.
320 PRINT "LambdaSpeak AI -- PlayCity and SP0256":PRINT
330 PRINT "1  the welcome, over a held chord"
340 PRINT "2  a word at a time, note between words"
350 PRINT "3  six channels, bass and arpeggio"
360 PRINT "4  allophones to the chip, over a drone"
370 PRINT "5  headroom: loud music, then quiet"
380 PRINT "6  the same line in the DECtalk allophone mode"
390 PRINT "q  quit":PRINT
400 PRINT "q or 1 to 6 ? ";
410 k$=INKEY$:IF k$="" THEN 410
420 IF k$="q" THEN GOTO 900
430 IF k$="1" THEN PRINT:GOSUB 1000:GOTO 400
440 IF k$="2" THEN PRINT:GOSUB 2000:GOTO 400
450 IF k$="3" THEN PRINT:GOSUB 3000:GOTO 400
460 IF k$="4" THEN PRINT:GOSUB 4000:GOTO 400
470 IF k$="5" THEN PRINT:GOSUB 5000:GOTO 400
480 IF k$="6" THEN PRINT:GOSUB 6000:GOTO 400
490 PRINT "not that one"
500 GOTO 400
900 |PCOFF
910 |SSA1
920 PRINT:PRINT "Silenced. |PLAYCITY,0 stops the emulation itself."
930 END
1000 REM -- the music first, because it holds on its own
1010 PRINT "chord, then the SP0256 over the top"
1020 |PCREG,0,7,&38
1030 |PCREG,0,0,239:|PCREG,0,1,0:|PCREG,0,8,7
1040 |PCREG,0,2,190:|PCREG,0,3,0:|PCREG,0,9,7
1050 |PCREG,0,4,159:|PCREG,0,5,0:|PCREG,0,10,7
1060 REM Three writes a channel and the chord is now self-sustaining.
1070 REM Whatever SPO does with the next two seconds, it keeps playing.
1080 w$="welcome to lambda speak A I":|SPO,@w$
1090 w$="this is the play city emulation":|SPO,@w$
1100 FOR t=1 TO 1500:NEXT
1110 |PCOFF
1120 RETURN
2000 REM -- a word at a time, the note stepping between words
2010 PRINT "the arpeggio advances between the words"
2020 RESTORE 2800
2030 FOR i=1 TO 9
2040 READ w$,n
2050 |PCNOTE,0,0,n,8
2060 |SPO,@w$
2065 GOSUB 7000
2070 NEXT
2080 FOR t=1 TO 600:NEXT
2090 |PCOFF
2100 RETURN
2800 DATA "welcome",239,"to",213,"lambda",190,"speak",159
2810 DATA "A I",142,"this",127,"is",119,"play",142,"city",159
3000 REM -- both chips: a bass note that holds, an arpeggio that moves
3010 PRINT "bass on the right chip, arpeggio on the left"
3020 |PCREG,1,7,&3E
3030 |PCREG,1,0,239:|PCREG,1,1,1:|PCREG,1,8,8
3040 RESTORE 3800
3050 FOR i=1 TO 6
3060 READ w$,n
3070 |PCNOTE,0,0,n,7
3080 |SPO,@w$
3085 GOSUB 7000
3090 NEXT
3100 FOR t=1 TO 800:NEXT
3110 |PCOFF
3120 RETURN
3800 DATA "six",239,"more",190,"channels",159
3810 DATA "two",142,"sound",127,"chips",119
4000 REM -- allophones straight to the chip, as a 1985 driver does it:
4010 REM    HH1 EH LL OW PA5 = "hello". The PA5 is not decoration -- an
4020 REM    SP0256 given an allophone and left alone sustains it for
4030 REM    ever, so a word with no pause after it rings on.
4040 PRINT "HH1 EH LL OW PA5, over a drone"
4050 |PCNOTE,0,0,478,7
4060 OUT &FBEE,&E2
4070 RESTORE 4800
4080 FOR i=1 TO 5
4090 READ a
4100 IF (INP(&FBEE) AND 64)<>0 THEN 4100
4110 OUT &FBEE,a
4120 NEXT
4130 FOR t=1 TO 2000:NEXT
4140 |PCOFF
4150 RETURN
4800 DATA 27,7,45,53,4
5000 REM -- headroom. The SP0256's output peaks near the top of the
5010 REM    mixer's range all by itself, and the sum is clipped, so the
5020 REM    music has to leave room for it.
5030 PRINT "amplitude 13 -- listen for crackle on the words"
5040 v=13:GOSUB 5500
5050 PRINT "and the same at amplitude 8"
5060 v=8:GOSUB 5500
5070 RETURN
5500 RESTORE 5800
5510 FOR i=1 TO 6
5520 READ w$,n
5530 |PCNOTE,0,0,n,v
5540 |SPO,@w$
5545 GOSUB 7000
5550 NEXT
5560 FOR t=1 TO 400:NEXT
5570 |PCOFF
5580 RETURN
5800 DATA "the",239,"music",213,"is",190,"too",179,"loud",159,"for",142
6000 REM -- the same line with the allophones spoken by DECtalk instead
6010 REM    of synthesised. Same allophone numbers, clearer voice, and
6020 REM    not authentic -- which is the point of having both.
6030 PRINT "allophone emulation mode (|EMUSSA1)"
6040 |PCREG,0,7,&38
6050 |PCREG,0,0,239:|PCREG,0,1,0:|PCREG,0,8,7
6060 |PCREG,0,2,159:|PCREG,0,3,0:|PCREG,0,9,7
6070 |EMUSSA1
6080 w$="welcome to lambda speak A I":|SPO,@w$
6090 FOR t=1 TO 2500:NEXT
6100 |PCOFF
6110 |SSA1
6120 PRINT "(back in the authentic SP0256 mode)"
6130 RETURN
7000 REM channel A only -- 3's bass is on the other chip and plays on
7010 FOR t=1 TO nd:NEXT
7020 |PCREG,0,8,0
7030 FOR t=1 TO ng:NEXT
7040 RETURN
