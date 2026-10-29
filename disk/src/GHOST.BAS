10 REM LambdaSpeak AI -- PCM upload, and a sample to upload
20 REM
30 REM GHOSTBUS.WAV came off the LambdaSpeak 1 and 3 sample disc. It is not
40 REM a RIFF file: 34514 bytes of raw unsigned 8-bit PCM behind a 128-byte
50 REM AMSDOS header, recorded at 16 kHz. Everything on those discs is
60 REM 16 kHz, because LambdaSpeak 3 read its samples one SPI transaction
70 REM per byte and its PCM path ran flat out at about that rate whatever
80 REM speed was asked for. 16000/125 = 128 is the card's rate parameter.
90 REM
100 REM Option 1 writes it into the card's FLASH, so it only needs doing
110 REM once -- after that the sample and its definition survive a reset
120 REM and a power cycle, and |PIANO,1 finds it again.
130 REM
140 REM Pages 180-247, which leaves the synthesised kit on the low pages.
150 MODE 2
160 p=180:n=68:a=&1200:s=1
170 PRINT "LambdaSpeak AI -- PCM upload":PRINT
180 PRINT "1  upload GHOSTBUS.WAV into the card  (once; takes a moment)"
190 PRINT "2  play it at its own pitch"
200 PRINT "3  an octave down, then up"
210 PRINT "4  four voices at once"
220 PRINT "5  the same bytes in rate mode, no definition needed"
230 PRINT "6  play it from the keyboard"
240 PRINT "q  quit":PRINT
250 k$=INKEY$:IF k$="" THEN 250
260 IF k$="q" THEN GOTO 900
270 IF k$="1" THEN GOSUB 1000
280 IF k$="2" THEN GOSUB 2000
290 IF k$="3" THEN GOSUB 3000
300 IF k$="4" THEN GOSUB 4000
310 IF k$="5" THEN GOSUB 5000
320 IF k$="6" THEN GOSUB 6000
330 GOTO 250
900 PRINT:PRINT "Back to the power-up mode."
910 |RESET
920 END
1000 REM -- upload, then tell note mode what it is
1010 PRINT:PRINT "MEMORY, then LOAD 34816 bytes to &1200 ..."
1020 MEMORY &11FF
1030 LOAD "GHOSTBUS.WAV",&1200
1040 PRINT "|PCMUP,";p;",";n;",&1200 -- into the card's flash ..."
1050 |PCMUP,180,68,&1200
1060 PRINT "|PCMDEF -- 68 pages at 16 kHz, sounding at C4"
1070 |PCMDEF,1,180,68,128,60
1080 PRINT "Stored. Option 1 is not needed again."
1090 RETURN
2000 REM -- note 60 is the root, so this is the recorded pitch
2010 PRINT:PRINT "|HIT,1,1,60,100"
2020 |PCMDEF,1,180,68,128,60
2030 |HIT,1,1,60,100
2040 RETURN
3000 PRINT:PRINT "notes 48 and 72 -- half speed, then double"
3010 |PCMDEF,1,180,68,128,60
3020 |HIT,1,1,48,100:GOSUB 8000:GOSUB 8000
3030 |HIT,2,1,72,100
3040 RETURN
4000 REM -- a chord. Four voices, four pitches, all at once.
4010 PRINT:PRINT "voices 1-4 on 60, 64, 67 and 72"
4020 |PCMDEF,1,180,68,128,60
4030 |HIT,1,1,60,100
4040 |HIT,2,1,64,100
4050 |HIT,3,1,67,100
4060 |HIT,4,1,72,100
4070 RETURN
5000 REM -- rate mode addresses pages directly and ignores the table
5010 PRINT:PRINT "|DRUMHZ,1 then |HIT,1,";p;",";n;",128"
5020 |DRUMHZ,1
5030 |HIT,1,180,68,128
5040 PRINT "  and at 64, an octave down"
5050 GOSUB 8000:GOSUB 8000
5060 |HIT,1,180,68,64
5070 RETURN
6000 PRINT:PRINT "|PIANO,1 -- SPACE comes back here."
6010 |PCMDEF,1,180,68,128,60
6020 |PIANO,1
6030 RETURN
8000 FOR t=1 TO 400:NEXT:RETURN
