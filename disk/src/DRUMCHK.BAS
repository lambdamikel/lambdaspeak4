10 REM LambdaSpeak AI -- is a drum kit actually in the store?
20 REM
30 REM DRUMMER, DRUM8 and SEQ all play silence if the
40 REM sample store is empty, and silence looks the
50 REM same as a broken engine, a broken mixer or a
60 REM broken bus. This tells those apart: it reads
70 REM the store back over the bus and says what is
80 REM in it, touching nothing.
90 REM
100 REM &F7 <page> <count> streams the store back, one
110 REM byte per read of &FBEE. A page is 512 bytes.
120 REM READ EVERY ONE: the card keeps serving store
130 REM bytes instead of status until the count runs
140 REM out, so stopping early leaves it mid-stream.
150 MODE 2
160 PRINT "LambdaDrum -- sample store check"
170 PRINT
180 PRINT "If the card is in a MIDI mode, press its"
190 PRINT "RESET button first."
200 PRINT
210 OUT &FBEE,255:OUT &FBEE,20:OUT &FBEE,255:FOR t=1 TO 400:NEXT
220 INPUT "Page (0-255, 1 is the first sample)";p
230 IF p<0 OR p>255 THEN 220
240 PRINT "reading page";p;"..."
250 OUT &FBEE,&F7:OUT &FBEE,p:OUT &FBEE,1
255 DIM f(15)
260 e=0:lo=255:hi=0
270 FOR i=0 TO 511
280 b=INP(&FBEE)
290 IF i<16 THEN f(i)=b
300 IF b=255 THEN e=e+1
310 IF b<lo THEN lo=b
320 IF b>hi THEN hi=b
330 NEXT
340 PRINT
350 IF e=512 THEN PRINT "ERASED -- all 512 bytes are &FF.":PRINT "No kit here. Load one with tools/kitloader.py.":GOTO 420
360 PRINT "DATA -- ";512-e;"bytes of 512 are not &FF"
370 PRINT "range";lo;"to";hi;" (127 is silence)"
375 PRINT "&FF means erased; 127 means silent audio."
376 PRINT "Page 0 can never hold a sample: 0 is the"
377 PRINT "protocol's parameter separator."
380 PRINT "first 16 bytes:";
390 FOR i=0 TO 15:PRINT " ";HEX$(f(i),2);:NEXT
400 PRINT
410 PRINT "Page 1 of the built-in kit starts 7F 85 8B."
420 PRINT
430 PRINT "The store is read-only here; nothing changed."
