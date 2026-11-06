10 REM LambdaSpeak AI -- ALF, through MIDI mode
20 REM The Ultimate MIDI Card mode, which is what
30 REM TRACKER and the tab composer drive.
40 REM
50 REM The bytes leave on GP30, the UART TX, at 31250
60 REM baud. That one pin feeds BOTH the MIDI DIN
70 REM socket J7 (through R15) and the logic-level
80 REM headers J2/J4 -- so this same program drives a
90 REM keyboard on the DIN socket or an S2 Waveblaster
100 REM wired straight to GP30 with Dupont leads.
110 REM Nothing here differs between the two.
120 REM
130 REM Song format and player: see asm/mplay.asm.
140 MODE 2
150 PRINT "ALF -- LambdaSpeak AI, MIDI mode"
160 PRINT "Ultimate MIDI Card compatible"
170 PRINT
180 REM A known mode first: &FF 20 leaves MIDI or
190 REM serial mode (a bare &FF starts a command
200 REM there), and the second &FF resets.
220 OUT &FBEE,255:OUT &FBEE,20:OUT &FBEE,255
230 FOR t=1 TO 400:NEXT
240 OUT &FBEE,&D0:OUT &FBEE,&42:OUT &FBEE,0
250 FOR t=1 TO 100:NEXT
260 PRINT "card in MIDI mode, 31250 baud"
270 PRINT
280 MEMORY &2800-1
290 LOAD"MPLAY.BIN"
300 PRINT "loading ALF.BIN ..."
310 LOAD"ALF.BIN",&2900
320 e=&2900+15916
330 POKE &2803,e-INT(e/256)*256
340 POKE &2804,INT(e/256)
350 PRINT "playing -- Q stops it."
360 CALL &2800
370 PRINT
380 PRINT "done."
