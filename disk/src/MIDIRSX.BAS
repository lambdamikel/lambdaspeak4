10 REM LambdaSpeak AI -- MIDI from BASIC, with the RSXs
20 REM
30 REM Needs something listening on the card's MIDI OUT: a sound module,
40 REM a synth, or a USB-MIDI interface. The card sends at 31250 baud
50 REM whether anything is there or not, so a silent run means the cable
60 REM and not the program.
70 REM
80 REM |MIDI FIRST, and that is not a politeness. |MIDINOTE and the rest
90 REM write MIDI bytes and nothing else, exactly as |HIT writes drum
100 REM parameters and nothing else -- the mode belongs to the card, not
110 REM to the command. Outside MIDI mode a status byte lands in the
120 REM card's &8x-&Bx parameter groups (&90 sets the speech rate) and
130 REM the note and velocity behind it are spoken as allophones.
140 REM
150 REM So this enters MIDI mode once, below, and leaves it at q. If you
160 REM break out with ESC instead, the card is STILL in MIDI mode and no
170 REM |command will work until you type |MIDIOFF.
180 REM
190 REM Channels are 1 to 16 and instruments 1 to 128, the way every
200 REM General MIDI chart numbers them. Velocity 0 is the note off.
210 REM The last parameter of |MIDINOTE is optional and is a duration in
220 REM frames, 1/50 s: with it, one command is on, wait, off.
222 REM
224 REM MIDI.BAS and MIDIU.BAS are this disc's other MIDI programs and
226 REM do the same job with OUT &FBEE, three writes to a note, which
228 REM is all there was before these commands existed.
230 MODE 1
235 DIM sc(7)
240 |MIDI
250 PRINT "LambdaSpeak AI -- MIDI from BASIC":PRINT
260 PRINT "1  a scale"
270 PRINT "2  a chord, held and let go"
280 PRINT "3  sixteen instruments"
290 PRINT "4  a drum pattern on channel 10"
300 PRINT "5  a tune, from DATA"
310 PRINT "6  controllers: volume and pan"
320 PRINT "7  |MIDIPANIC -- stop everything"
330 PRINT "q  quit":PRINT
340 PRINT "q or 1 to 7 ? ";
350 k$=INKEY$:IF k$="" THEN 350
360 IF k$="q" THEN GOTO 900
370 IF k$="1" THEN PRINT:GOSUB 1000:GOTO 340
380 IF k$="2" THEN PRINT:GOSUB 2000:GOTO 340
390 IF k$="3" THEN PRINT:GOSUB 3000:GOTO 340
400 IF k$="4" THEN PRINT:GOSUB 4000:GOTO 340
410 IF k$="5" THEN PRINT:GOSUB 5000:GOTO 340
420 IF k$="6" THEN PRINT:GOSUB 6000:GOTO 340
430 IF k$="7" THEN PRINT:GOSUB 7000:GOTO 340
440 REM Answer every key. A menu that silently goes back to the poll
450 REM looks exactly like a machine that has stopped listening, which
460 REM is the one bug ECHO.BAS shipped with.
470 PRINT "not that one"
480 GOTO 340
900 |MIDIPANIC
910 |MIDIOFF
920 PRINT "quit -- |MIDIOFF sent, back to the power-up mode."
930 END
1000 REM -- a scale, one |MIDINOTE per note
1010 REM
1020 REM The fourth parameter does the whole note: on, ten frames, off.
1030 REM Without it you would write two |MIDINOTEs and your own delay.
1040 PRINT "|MIDIPROG,1,1 then C major up and down"
1050 |MIDIPROG,1,1
1060 RESTORE 1200
1070 FOR i=0 TO 7:READ sc(i):NEXT i
1080 FOR i=0 TO 7:|MIDINOTE,1,sc(i),100,10:NEXT i
1090 FOR i=6 TO 0 STEP -1:|MIDINOTE,1,sc(i),100,10:NEXT i
1100 RETURN
1200 DATA 60,62,64,65,67,69,71,72
2000 REM -- a chord, which needs the note off to be its own command
2010 REM
2020 REM This is the thing |MIDIPIANO does with your fingers and a sample
2030 REM piano cannot do at all: four notes start, all four sustain for
2040 REM as long as nobody says otherwise, and they stop one at a time.
2050 PRINT "|MIDIPROG,1,20 -- Church Organ, so it sustains"
2060 |MIDIPROG,1,20
2070 PRINT "C E G B held ..."
2080 |MIDINOTE,1,60,100
2090 |MIDINOTE,1,64,90
2100 |MIDINOTE,1,67,90
2110 |MIDINOTE,1,71,80
2120 FOR t=1 TO 2000:NEXT
2130 PRINT "... and let go one at a time"
2140 |MIDINOTE,1,71,0:FOR t=1 TO 600:NEXT
2150 |MIDINOTE,1,67,0:FOR t=1 TO 600:NEXT
2160 |MIDINOTE,1,64,0:FOR t=1 TO 600:NEXT
2170 |MIDINOTE,1,60,0
2180 RETURN
3000 REM -- one instrument out of each General MIDI family
3010 REM
3020 REM |MIDIPROG is its own command and not a parameter of |MIDINOTE
3030 REM for exactly this reason: it is said once and then a phrase is
3040 REM played. Sent with every note it would reload the patch between
3050 REM the notes of a chord.
3060 PRINT "the sixteen GM families, three notes each"
3070 FOR p=1 TO 121 STEP 8
3080 PRINT "  |MIDIPROG,1,";p
3090 |MIDIPROG,1,p
3100 |MIDINOTE,1,60,100,8
3110 |MIDINOTE,1,64,100,8
3120 |MIDINOTE,1,67,100,12
3130 IF INKEY$<>"" THEN p=121
3140 NEXT
3150 PRINT "  (any key stops it early)"
3160 RETURN
4000 REM -- channel 10 is the General MIDI drum kit
4010 REM
4020 REM On channel 10 the note number picks a drum instead of a pitch,
4030 REM so no |MIDIPROG is needed: 36 is the bass drum, 38 the snare,
4040 REM 42 the closed hi-hat, 46 the open one, 49 a crash.
4050 PRINT "four bars on channel 10"
4060 FOR b=1 TO 4
4070 |MIDINOTE,10,36,110,6
4080 |MIDINOTE,10,42,70,6
4090 |MIDINOTE,10,38,100,6
4100 |MIDINOTE,10,42,70,6
4110 NEXT
4120 |MIDINOTE,10,49,110,25
4130 RETURN
5000 REM -- a tune, the way you would really write one down
5010 REM
5020 REM Note then frames, 0 for a rest, -1 to stop. Frere Jacques, so
5030 REM that a wrong note is obvious.
5040 PRINT "|MIDIPROG,1,74 -- Flute"
5050 |MIDIPROG,1,74
5060 RESTORE 5200
5070 READ n,d
5080 IF n<0 THEN RETURN
5090 IF n>0 THEN |MIDINOTE,1,n,100,d:GOTO 5070
5100 FOR t=1 TO d*30:NEXT
5110 GOTO 5070
5200 DATA 60,10, 62,10, 64,10, 60,10
5210 DATA 60,10, 62,10, 64,10, 60,10
5220 DATA 64,10, 65,10, 67,20
5230 DATA 64,10, 65,10, 67,20
5240 DATA 67,5, 69,5, 67,5, 65,5, 64,10, 60,10
5250 DATA 67,5, 69,5, 67,5, 65,5, 64,10, 60,10
5260 DATA 60,10, 55,10, 60,20
5270 DATA 60,10, 55,10, 60,20
5280 DATA -1,0
6000 REM -- |MIDICC: anything the MIDI spec calls a controller
6010 REM
6020 REM 7 is channel volume, 10 is pan, 64 the sustain pedal, 1 the
6030 REM modulation wheel, 123 all notes off. One command covers the lot,
6040 REM which is why there is no |MIDIVOLUME.
6050 PRINT "|MIDIPROG,1,49 -- strings, held while cc7 sweeps"
6060 |MIDIPROG,1,49
6070 |MIDICC,1,7,127
6080 |MIDINOTE,1,60,100
6090 |MIDINOTE,1,67,100
6100 PRINT "  volume down ..."
6110 FOR v=127 TO 0 STEP -8:|MIDICC,1,7,v:FOR t=1 TO 60:NEXT t:NEXT v
6120 PRINT "  ... and up"
6130 FOR v=0 TO 127 STEP 8:|MIDICC,1,7,v:FOR t=1 TO 60:NEXT t:NEXT v
6140 PRINT "  pan left to right"
6150 FOR v=0 TO 127 STEP 8:|MIDICC,1,10,v:FOR t=1 TO 40:NEXT t:NEXT v
6160 |MIDICC,1,10,64
6170 |MIDINOTE,1,60,0
6180 |MIDINOTE,1,67,0
6190 RETURN
7000 REM -- the command for when a program stopped with a chord down
7010 REM
7020 REM Controller 123, All Notes Off, on all sixteen channels. The same
7030 REM thing |MIDIPIANO's f0 key sends.
7040 PRINT "two notes, left sounding, then |MIDIPANIC"
7050 |MIDIPROG,1,20
7060 |MIDINOTE,1,60,100
7070 |MIDINOTE,1,64,100
7080 FOR t=1 TO 2000:NEXT
7090 |MIDIPANIC
7100 PRINT "  silence."
7110 RETURN
