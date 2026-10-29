10 REM LambdaSpeak AI -- PCM upload, and a sample to upload
20 REM
30 REM GHOST1/GHOST2.WAV are the two halves of GHOSTBUS.WAV off LambdaSpeak
40 REM 1 and 3's own sample disc. Not a RIFF file: raw unsigned 8-bit PCM,
50 REM 34514 bytes. The rate it was RECORDED at is not written down
60 REM anywhere: LambdaSpeak 3's |PLAY asked for 125 kHz, which its
70 REM EEPROM could not do, so it simply ran flat out. 16 kHz was the
80 REM first guess and played much too high; 8 kHz is the default now
85 REM and option 7 cycles the rest. r*125 is the card's parameter.
90 REM
100 REM Two files, not one, and loaded at &4000. The binary has to land
110 REM above HIMEM, so MEMORY drops HIMEM below it -- but the workspace
120 REM every background ROM reserves at init stays near the top of RAM,
130 REM and MEMORY does not move it. With four ROMs on the card and AMSDOS
140 REM as well there is less room up there than a bare machine has, so one
150 REM 34 KB load from &1200 ran into it and the CPC said Memory full on
160 REM the LOAD. Two 17 KB loads end at &8400, nowhere near it.
170 REM
180 REM Option 1 writes into the card's FLASH, so it only needs running
190 REM once -- the sample and its definition both survive a power cycle.
200 REM Pages 180-247, and SAMPLE 2 -- sample 1 is where PIANO.BAS
201 REM puts a piano, because |PIANO with no argument plays sample 1
202 REM and that is the one that ought to be a piano. The low pages
203 REM stay free for the drum kit.
205 REM The rate is a GUESS until someone hears it. 128 (16 kHz) came
206 REM from LambdaSpeak 3 saturating there, and it played much too high
207 REM -- so 64 it is, which is also what measuring the pitch said.
210 MODE 2:r=64
220 PRINT "LambdaSpeak AI -- PCM upload"
230 PRINT "HIMEM is &";HEX$(HIMEM,4);" -- the loads end at &8400":PRINT
240 PRINT "1  upload the sample into the card  (once; takes a moment)"
250 PRINT "2  play it at its own pitch"
260 PRINT "3  an octave down, then up"
270 PRINT "4  four voices at once"
280 PRINT "5  the same bytes in rate mode, no definition needed"
290 PRINT "6  play it from the keyboard"
295 PRINT "7  try another rate for it  (now";r;"- ";r*125;"Hz)"
300 PRINT "q  quit":PRINT
310 k$=INKEY$:IF k$="" THEN 310
320 IF k$="q" THEN GOTO 900
330 IF k$="1" THEN GOSUB 1000
340 IF k$="2" THEN GOSUB 2000
350 IF k$="3" THEN GOSUB 3000
360 IF k$="4" THEN GOSUB 4000
370 IF k$="5" THEN GOSUB 5000
380 IF k$="6" THEN GOSUB 6000
385 IF k$="7" THEN GOSUB 7000
390 GOTO 310
900 PRINT:PRINT "Back to the power-up mode."
910 |RESET
920 END
1000 REM -- upload both halves, then say what the sample is
1010 PRINT:PRINT "MEMORY &3FFF ..."
1020 MEMORY &3FFF
1030 PRINT "LOAD GHOST1.WAV -- 17408 bytes to &4000"
1040 LOAD "GHOST1.WAV",&4000
1050 PRINT "|PCMUP,180,34,&4000 -- into the card's flash ..."
1060 |PCMUP,180,34,&4000
1070 PRINT "LOAD GHOST2.WAV"
1080 LOAD "GHOST2.WAV",&4000
1090 PRINT "|PCMUP,214,34,&4000 ..."
1100 |PCMUP,214,34,&4000
1110 PRINT "|PCMDEF -- 68 pages at";r*125;"Hz, sounding at C4"
1120 |PCMDEF,2,180,68,r,60
1130 PRINT "Stored. Option 1 is not needed again."
1140 RETURN
2000 REM -- note 60 is the root, so this is the recorded pitch
2010 PRINT:PRINT "|HIT,1,2,60,100"
2020 |PCMDEF,2,180,68,r,60
2030 |HIT,1,2,60,100
2040 RETURN
3000 PRINT:PRINT "notes 48 and 72 -- half speed, then double"
3010 |PCMDEF,2,180,68,r,60
3020 |HIT,1,2,48,100:GOSUB 8000:GOSUB 8000
3030 |HIT,2,2,72,100
3040 RETURN
4000 REM -- a chord. Four voices, four pitches, all at once.
4010 PRINT:PRINT "voices 1-4 on 60, 64, 67 and 72"
4020 |PCMDEF,2,180,68,r,60
4030 |HIT,1,2,60,100
4040 |HIT,2,2,64,100
4050 |HIT,3,2,67,100
4060 |HIT,4,2,72,100
4070 RETURN
5000 REM -- rate mode addresses pages directly and ignores the table
5010 PRINT:PRINT "|DRUMHZ,1 then |HIT,1,180,68,";r
5020 |DRUMHZ,1
5030 |HIT,1,180,68,r
5040 PRINT "  and an octave below that"
5050 GOSUB 8000:GOSUB 8000
5060 |HIT,1,180,68,r/2
5070 RETURN
6000 PRINT:PRINT "|PIANO,2 -- 1 is the piano. SPACE returns."
6010 |PCMDEF,2,180,68,r,60
6020 |PIANO,2
6030 RETURN
7000 REM -- the rate the sample was recorded at, by ear
7010 PRINT:PRINT "8 kHz = 64, 11 kHz = 88, 16 kHz = 128, 22 kHz = 176"
7020 i=i+1:IF i>3 THEN i=0
7021 r=64:IF i=1 THEN r=88
7022 IF i=2 THEN r=128
7023 IF i=3 THEN r=176
7030 PRINT "now";r;"- ";r*125;"Hz, so";34816/(r*125);"seconds long"
7040 |PCMDEF,2,180,68,r,60
7050 |HIT,1,2,60,100
7060 RETURN
8000 FOR t=1 TO 400:NEXT:RETURN
