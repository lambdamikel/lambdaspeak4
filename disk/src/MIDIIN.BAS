10 REM LambdaSpeak AI -- MIDI in, the LambdaSpeak 3 way
20 REM Monitor mode &FF 10, in BASIC. LS3's MIDIMON.BAS
30 REM needed MAXAM for this; the protocol is the same.
40 REM Poll for 1, write anything to fetch, then read.
50 MODE 2
60 PRINT "MIDI IN monitor via serial mode (&F1)"
70 PRINT
80 OUT &FBEE,&F1
90 WAIT &FBEE,16
100 OUT &FBEE,255:OUT &FBEE,30
110 WAIT &FBEE,16
120 OUT &FBEE,6
130 WAIT &FBEE,16
140 OUT &FBEE,255:OUT &FBEE,10
150 PRINT "Listening at 31250 baud. ESC to stop."
160 PRINT
170 IF INP(&FBEE)<>1 THEN 170
180 OUT &FBEE,0
190 b=INP(&FBEE)
200 IF b>=128 THEN PRINT:PRINT HEX$(b,2);" "; ELSE PRINT HEX$(b,2);" ";
210 GOTO 170
