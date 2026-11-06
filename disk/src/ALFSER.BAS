10 REM LambdaSpeak AI -- ALF, through &F1 serial mode
20 REM LambdaSpeak 3's own way of carrying MIDI:
30 REM serial mode at baud index 6 = 31250.
40 REM
50 REM Same wire as ALFEA.BAS -- GP30, the UART TX,
60 REM feeding both the MIDI DIN socket J7 and the
70 REM logic-level headers. Only the card's mode
80 REM differs, not the destination.
90 REM
100 REM A known mode first: &FF 20 leaves MIDI or
110 REM serial mode, and the second &FF resets. It
120 REM is silent: the card drops a 20 after &FF.
150 MODE 2
160 PRINT "ALF -- LambdaSpeak AI, &F1 serial mode"
170 PRINT "LambdaSpeak 3 compatible"
180 PRINT
190 OUT &FBEE,255:OUT &FBEE,20:OUT &FBEE,255
200 FOR t=1 TO 400:NEXT
223 OUT &FBEE,&F1:WAIT &FBEE,16
230 OUT &FBEE,255:OUT &FBEE,30:WAIT &FBEE,16
240 OUT &FBEE,6:WAIT &FBEE,16
250 OUT &FBEE,255:OUT &FBEE,16:WAIT &FBEE,16
260 PRINT "serial mode, 31250 baud, direct"
270 PRINT "(READY is 16 here, not 32)"
280 PRINT
290 REM ALF.BIN holds no &FF byte at all, so it
300 REM needs no escaping -- &FF is the command
310 REM introducer in serial mode and would eat the
320 REM byte after it. Check any other song first.
330 MEMORY &2800-1
340 LOAD"MPLAY.BIN"
350 PRINT "loading ALF.BIN ..."
360 LOAD"ALF.BIN",&2900
370 e=&2900+15916
380 POKE &2803,e-INT(e/256)*256
390 POKE &2804,INT(e/256)
400 PRINT "playing -- Q stops it."
410 CALL &2800
420 PRINT
430 PRINT "done."
