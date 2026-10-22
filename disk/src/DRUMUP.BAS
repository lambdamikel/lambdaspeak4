10 REM LambdaSpeak AI -- the &FE/&F9 upload, from the CPC
20 REM
30 REM Step 5 of the bring-up was passed by building a
40 REM kit on the card from the USB console, which left
50 REM the upload WIRE FORMAT untested on purpose: a
60 REM silence could otherwise have been the protocol,
70 REM the store, the engine, the mixer or the analog
80 REM path. This is that remaining question, and only
90 REM that one -- it never plays a note.
100 REM
110 REM &F9 <page> <count> then 512 bytes per page is
120 REM the upload. (&FE is the same but plays the page
130 REM back; &F9 is the quiet one, which is what a
140 REM protocol test wants.)
150 REM
160 REM NON-DESTRUCTIVE: page 255 is read and kept
170 REM first, then written back at the end. A kit
180 REM loads from page 0 up, so the top page is very
190 REM likely free anyway.
200 MODE 2
210 PRINT "LambdaDrum -- upload protocol test"
220 PRINT
230 PRINT "If the card is in a MIDI mode, press its"
240 PRINT "RESET button first. Takes about a minute."
250 PRINT
260 DIM o(511)
270 p=255
280 OUT &FBEE,255:OUT &FBEE,20:OUT &FBEE,255:FOR t=1 TO 400:NEXT
290 PRINT "1. saving page";p
300 OUT &FBEE,&F7:OUT &FBEE,p:OUT &FBEE,1
310 FOR i=0 TO 511:o(i)=INP(&FBEE):NEXT
320 PRINT "2. uploading a test pattern"
330 OUT &FBEE,&F9:OUT &FBEE,p:OUT &FBEE,1
340 FOR i=0 TO 511:OUT &FBEE,(i*7+13) AND 255:NEXT
350 PRINT "3. reading it back"
360 bad=-1
370 OUT &FBEE,&F7:OUT &FBEE,p:OUT &FBEE,1
380 FOR i=0 TO 511
390 b=INP(&FBEE)
400 IF b<>((i*7+13) AND 255) AND bad=-1 THEN bad=i:gb=b
410 NEXT
420 PRINT "4. putting page";p;"back"
430 OUT &FBEE,&F9:OUT &FBEE,p:OUT &FBEE,1
440 FOR i=0 TO 511:OUT &FBEE,o(i):NEXT
450 PRINT
460 IF bad=-1 THEN PRINT "PASS -- 512 bytes round-tripped exactly.":GOTO 490
470 PRINT "FAIL -- byte";bad;"read";gb
480 PRINT "expected";(bad*7+13) AND 255
490 PRINT
500 PRINT "The pattern covers every value including"
510 PRINT "&FF and &EE, so an escape or a starved read"
520 PRINT "would show up as a mismatch."
