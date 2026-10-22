10 REM LambdaSpeak AI -- MP3 jukebox
20 REM A port of LambdaSpeak 3's MP3.BAS. There is no
30 REM MP3 command group: the YX5300 is a UART device,
40 REM so the CPC talks to it through serial mode.
50 REM
60 REM Needs an SD card in the module with 01/001.mp3
70 REM upwards -- command &0F takes folder, then file.
80 MODE 2
90 PRINT "LambdaSpeak AI MP3 Serial Jukebox"
100 PRINT
110 PRINT "1-9  play that track"
120 PRINT "z x  volume up / down      m  max volume"
130 PRINT "SPACE  pause and resume    r  reset module"
140 PRINT "q    quit"
150 PRINT
160 p=0
170 OUT &FBEE,&F1:WAIT &FBEE,16
180 REM The module wants 9600, which is baud index 2.
190 REM Set it rather than trusting the default: the
200 REM rate survives leaving and re-entering serial
210 REM mode, so ALFSER.BAS leaves it at 31250.
220 OUT &FBEE,255:OUT &FBEE,30:WAIT &FBEE,16
230 OUT &FBEE,2:WAIT &FBEE,16
240 a=&C:b=0:c=0:GOSUB 1000
250 PRINT "9600 baud, module reset."
260 PRINT
270 a$=INKEY$:IF a$="" THEN 270
280 IF a$="q" THEN OUT &FBEE,255:OUT &FBEE,20:END
290 IF a$="r" THEN PRINT "Reset":a=&C:b=0:c=0:GOSUB 1000:GOTO 270
300 IF a$="z" THEN PRINT "Volume up":a=4:b=0:c=0:GOSUB 1000:GOTO 270
310 IF a$="x" THEN PRINT "Volume down":a=5:b=0:c=0:GOSUB 1000:GOTO 270
320 IF a$="m" THEN PRINT "Max volume":a=6:b=0:c=30:GOSUB 1000:GOTO 270
330 IF a$=" " AND p=0 THEN PRINT "Pause":a=&E:b=0:c=0:GOSUB 1000:p=1:GOTO 270
340 IF a$=" " AND p=1 THEN PRINT "Resume":a=&D:b=0:c=0:GOSUB 1000:p=0:GOTO 270
350 t=VAL(a$):IF t<1 OR t>9 THEN 270
360 PRINT "Play 01/00";t;".mp3"
370 a=&F:b=1:c=t:GOSUB 1000
380 GOTO 270
1000 REM -- one YX5300 frame, then flush it
1010 REM 7E FF 06 <cmd> <fb> <parmH> <parmL> EF
1020 REM &FF is the command introducer in serial mode,
1030 REM so a literal 255 is sent as &FF &FF. That is
1040 REM why the second byte below is doubled.
1050 OUT &FBEE,&7E
1060 OUT &FBEE,&FF:OUT &FBEE,&FF
1070 OUT &FBEE,&6
1080 OUT &FBEE,a
1090 OUT &FBEE,&0
1100 OUT &FBEE,b
1110 OUT &FBEE,c
1120 OUT &FBEE,&EF
1130 REM &FF 2 sends the buffer to the UART in one go
1140 OUT &FBEE,255:OUT &FBEE,2:WAIT &FBEE,16
1150 RETURN
