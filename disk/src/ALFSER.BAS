10 REM LambdaSpeak AI -- ALF, through &F1 serial mode
20 REM LambdaSpeak 3's own way of carrying MIDI:
30 REM serial mode at baud index 6 = 31250.
40 REM
50 REM Same wire as ALFEA.BAS -- GP30, the UART TX,
60 REM feeding both the MIDI DIN socket J7 and the
70 REM logic-level headers. Only the card's mode
80 REM differs, not the destination.
90 REM
100 REM NOTE: there is no way out of &EA except the
110 REM card's RESET button. If ALFEA.BAS was run
120 REM since the last reset, press RESET now, or
130 REM line 220 will wait for a READY that the
140 REM card is not in a position to send.
150 MODE 2
160 PRINT "ALF -- LambdaSpeak AI, &F1 serial mode"
170 PRINT "LambdaSpeak 3 compatible"
180 PRINT
190 PRINT "If &EA was used since the last reset,"
200 PRINT "press the card's RESET button, then a key."
210 a$=INKEY$:IF a$="" THEN 210
215 REM No serial escape needed here, and sending one
216 REM is worse than useless: after the RESET above the
217 REM card is in a speech mode, where the 20 of &FF 20
218 REM is not a command but allophone EY -- so the demo
219 REM opened by saying "ehy". &F1 reaches serial mode
220 REM from a speech mode directly, and from serial mode
221 REM it is a harmless data byte with the status already
222 REM reading 16, so this line works from either.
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
