10 REM LambdaSpeak AI -- ROMUP: the CPC reflashes the card's ROM slots
20 REM
30 REM TEST.ROM is a 16 KB expansion ROM built from rom/testrom.asm. It is
40 REM deliberately tiny and it is OURS -- the DK'tronics speech ROM and the
50 REM game ROMs are not ours to put on a disc. It answers "did it work?"
60 REM twice over: its init prints a banner during the ROM walk, so a reset
70 REM shows it without typing anything, and it adds one RSX, UPTEST.
80 REM
90 REM The card has eight slots. You CANNOT write the one you are running
100 REM from -- rewriting the code underneath the program doing the writing
110 REM is not something deferring the flash write can fix -- so with
120 REM LSAI.ROM is in slot 6, so use any of 0-5 or 7 -- and 0 to 3
125 REM are empty. The card refuses its own slot out loud
130 REM and still swallows the 16 KB, so the protocol stays in step.
140 REM
150 REM The card serves the new image the moment the last byte lands, and
160 REM commits it to flash afterwards. But the CPC learns a ROM's commands
170 REM only in the ROM walk at a reset, so UPTEST needs a ROM number and a
180 REM reset. Give the flash a second before you power off.
190 MODE 2
200 PRINT "LambdaSpeak AI -- |ROMUP"
210 PRINT STRING$(24,"-"):PRINT
220 PRINT "This OVERWRITES one of the card's eight 16 KB ROM slots."
230 PRINT "Whatever is in it now is gone. Slot 2 is LSAI.ROM itself"
240 PRINT "and the card will refuse it.":PRINT
250 PRINT "Slot 3 is the usual one to spare.":PRINT
260 INPUT "Slot to overwrite (0-7, not 6, -1 quits)";s
270 IF s=-1 THEN PRINT "Nothing written.":END
280 IF s<0 OR s>3 THEN PRINT "0 to 3.":GOTO 260
290 PRINT
300 PRINT "MEMORY &3FFF ..."
310 MEMORY &3FFF
320 PRINT "LOAD TEST.ROM to &4000 -- 16384 bytes ..."
330 LOAD "TEST.ROM",&4000
340 PRINT "a quick look at what was loaded:"
350 PRINT "  first bytes";PEEK(&4000);PEEK(&4001);PEEK(&4002);PEEK(&4003)
360 PRINT "  (1 0 1 0 is a background ROM header)"
370 IF PEEK(&4000)<>1 THEN PRINT "That is not a ROM image.":END
380 PRINT
390 PRINT "|ROMUP,";s;",&4000 -- 16 KB out through &FBEE ..."
400 |ROMUP,s,&4000
410 PRINT "sent.":PRINT
420 PRINT "If the card just said it is the slot it runs from, pick"
430 PRINT "another one. Otherwise it is stored. The CPC learns a"
440 PRINT "ROM's commands only when it resets, so:":PRINT
450 PRINT "  |ROMNUM,";s;",n   to give it a ROM number, if it has none"
460 PRINT "  then reset        its banner joins the boot messages,"
470 PRINT "                    and |UPTEST answers"
480 PRINT
490 PRINT "A slot with no ROM number answers to nothing, so a slot"
500 PRINT "that was silent stays silent until |ROMNUM gives it one."
510 PRINT "255 silences a slot again."
520 END
