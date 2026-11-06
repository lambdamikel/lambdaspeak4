10 REM LambdaSpeak AI -- MIDI the Ultimate MIDI Card way
20 REM This is what TRACKER and the tablature composer drive.
30 REM &FBEE write = a byte out. &FBFE read = is one waiting.
40 REM &FBEE read  = the next byte in, and taking it drops it.
50 REM
60 REM The bytes leave on GP30, the UART TX, at 31250 baud.
70 REM That pin feeds the MIDI DIN socket J7 (through R15)
80 REM and the logic-level headers, so a keyboard on DIN or
90 REM an S2 Waveblaster on Dupont leads both work unchanged.
100 MODE 2
110 PRINT "MIDI mode -- Ultimate MIDI Card"
120 PRINT
130 REM In MIDI mode every byte is MIDI; &FF 20 leaves.
140 REM So reset first, and do NOT wait on the
150 REM status afterwards -- &FBEE then answers MIDI IN
160 REM and a WAIT for bit 7 would never return.
170 OUT &FBEE,255:OUT &FBEE,20:OUT &FBEE,255:FOR t=1 TO 500:NEXT
180 OUT &FBEE,&D0:OUT &FBEE,&42:OUT &FBEE,0:FOR t=1 TO 100:NEXT
190 PRINT "Keys 1-8 play a scale."
200 PRINT "Incoming MIDI prints below."
210 PRINT "Active sensing (FE) and clock (F8) are"
220 PRINT "hidden, or they would bury everything."
230 PRINT "ESC twice to stop."
240 PRINT
250 DIM n(8)
260 FOR i=1 TO 8:READ n(i):NEXT
270 DATA 60,62,64,65,67,69,71,72
280 REM -- the keyboard is checked EVERY pass, not just
290 REM when the MIDI input happens to be idle: a
300 REM keyboard sending active sensing never goes idle.
310 a$=INKEY$
320 IF a$<>"" THEN GOSUB 1000
330 IF INP(&FBFE)=0 THEN 310
340 b=INP(&FBEE)
350 IF b=&FE OR b=&F8 THEN 310
360 IF b>=128 THEN PRINT
370 PRINT HEX$(b,2);" ";
380 GOTO 310
1000 REM -- play the note for this key
1010 k=VAL(a$)
1020 IF k<1 OR k>8 THEN RETURN
1030 p=n(k)
1040 PRINT:PRINT "note";p;
1050 OUT &FBEE,&90:OUT &FBEE,p:OUT &FBEE,100
1060 FOR t=1 TO 150:NEXT
1070 OUT &FBEE,&80:OUT &FBEE,p:OUT &FBEE,0
1080 RETURN
