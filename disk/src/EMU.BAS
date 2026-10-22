10 REM LambdaSpeak AI -- the four speech modes, same word
20 REM
30 REM &E2/&E1 are the SP0256-AL2 emulation: the
40 REM allophones are synthesised, 1985 voice.
50 REM &ED/&EC are the ALLOPHONE EMULATION modes:
60 REM the same allophone numbers, spoken by DECtalk
70 REM instead. Clearer, and not authentic -- that is
80 REM the point of having both.
90 REM
100 REM The DK'tronics modes answer on &FBFE, not
110 REM &FBEE, and their two status bits are swapped.
120 REM Writes are taken on either port; only reads
130 REM are decoded per mode, as the CPLD did.
140 REM
150 REM &ED/&EC buffer: a write only marks the stream
160 REM dirty and it is spoken once the CPC stops
170 REM writing. So expect a pause, not instant sound.
180 MODE 2
190 PRINT "LambdaSpeak AI -- speech mode comparison"
200 PRINT
210 PRINT "HELLO = HH1 EH LL OW PA5"
220 PRINT
230 OUT &FBEE,255:OUT &FBEE,20:OUT &FBEE,255:FOR t=1 TO 400:NEXT
240 FOR m=1 TO 4
250 RESTORE 650
260 FOR k=1 TO m:READ nm$,cb,pt,bz:NEXT
270 PRINT nm$;
280 OUT &FBEE,cb
290 FOR t=1 TO 200:NEXT
300 PRINT "  status ";HEX$(INP(pt),2);
310 RESTORE 700
320 FOR k=1 TO 5
330 READ al
340 IF (INP(pt) AND bz)<>0 THEN 340
350 OUT pt,al
360 NEXT
370 FOR t=1 TO 3000:NEXT
380 PRINT " -> ";HEX$(INP(pt),2)
390 NEXT
400 PRINT
410 PRINT "All four should have said HELLO:"
420 PRINT "two in the chip's voice, two in DECtalk's."
430 PRINT
440 PRINT "Idle status is &BF/&3F in the SP0 modes"
450 PRINT "(unused bits float high on the real part)"
460 PRINT "and &80/&40 in the emulation modes."
470 PRINT
480 PRINT "If a mode said nothing, STATUS.BAS watches"
490 PRINT "the byte continuously and 'h' on the USB"
500 PRINT "console replays the three-read handshake"
510 PRINT "for all four modes without the CPC."
520 END
650 DATA "SSA-1 SP0 (the real chip)",&E2,&FBEE,64
660 DATA "SSA-1 Emu (DECtalk)      ",&ED,&FBEE,64
670 DATA "DK SP0    (4 MHz crystal)",&E1,&FBFE,128
680 DATA "DK Emu    (DECtalk)      ",&EC,&FBFE,128
700 DATA 27,7,45,53,4
