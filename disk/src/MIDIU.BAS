10 REM LambdaSpeak AI -- MIDI the Ultimate MIDI Card way (&EA)
20 REM This is what TRACKER and the tablature composer drive.
30 REM &FBEE write = a byte out. &FBFE read = is one waiting.
40 REM &FBEE read  = the next byte in, and taking it drops it.
50 MODE 2
60 PRINT "MIDI via &EA -- Ultimate MIDI Card"
70 PRINT
80 REM Reset first: nothing escapes &EA, since every
90 REM byte 0-255 is legal MIDI (&FF is System Reset).
100 OUT &FBEE,&FF:FOR t=1 TO 300:NEXT:WAIT &FBEE,128
105 OUT &FBEE,&EA
110 PRINT "Keys 1-8 play notes. Anything in on the"
120 PRINT "MIDI cable is printed. ESC to stop."
130 PRINT
140 REM -- the notes the number keys send
150 DIM n(8)
160 FOR i=1 TO 8:READ n(i):NEXT
170 DATA 60,62,64,65,67,69,71,72
180 REM -- the loop: play what is typed, print what arrives
190 IF INP(&FBFE)=0 THEN 250
200 b=INP(&FBEE)
210 IF b>=128 THEN PRINT:PRINT HEX$(b,2);" "; ELSE PRINT HEX$(b,2);" ";
220 GOTO 190
250 a$=INKEY$:IF a$="" THEN 190
260 k=VAL(a$):IF k<1 OR k>8 THEN 190
270 p=n(k)
280 OUT &FBEE,&90:OUT &FBEE,p:OUT &FBEE,100
290 FOR t=1 TO 150:NEXT
300 OUT &FBEE,&80:OUT &FBEE,p:OUT &FBEE,0
310 GOTO 190
