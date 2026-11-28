#!/usr/bin/env python3
"""Write DSKCOPY.BAS from DSKCOPY.bin (rasm dskcopy.asm -o DSKCOPY).

The machine code goes in as DATA lines with a checksum, so the program is
plain ASCII BASIC: it goes on any disc, Vortex or Amstrad, and can be typed
in. GPL-3.

    python3 dskcopy_bas.py [DSKCOPY.bin]
"""
import os, sys

here = os.path.dirname(os.path.abspath(__file__))
code = open(sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, 'DSKCOPY.bin'), 'rb').read()
assert len(code) < 0x600, 'the code must end below the track buffer at &4600'

head = r'''10 ' DSKCOPY -- the disc in LambdaSpeak AI's drive onto a real disc in drive A
20 ' LambdaSpeak 4, GPL-3. The machine code is disk/asm/dskcopy.asm
30 MEMORY &3FFF:RESTORE 1000:a=&4000:s=0
40 READ d$:IF d$="*" THEN 60
50 v=VAL("&"+d$):POKE a,v:a=a+1:s=s+v:GOTO 40
60 IF s<>{SUM} OR a<>&{END:X} THEN PRINT"The DATA lines are damaged.":END
70 MODE 2:PRINT"DSKCOPY -- the disc in LambdaSpeak AI's drive onto a real disc in drive A"
80 PRINT:PRINT"Track by track, straight from the card's drive (the Vortex drive at &FBF6)"
90 PRINT"to drive A: each track is formatted with the same sectors, written, and read"
100 PRINT"back. Any format comes across: DATA, SYSTEM, IBM."
110 PRINT:PRINT"ANYTHING ON THE DISC IN DRIVE A IS LOST."
120 PRINT:PRINT"Put the disc to copy into the card's drive (from the PC: tools/dskloader.py"
130 PRINT"or the loader), and a disc you can spare into drive A."
140 WHILE INKEY$<>"":WEND:PRINT:PRINT"Copy now? (Y/N) ";
150 k$=UPPER$(INKEY$):IF k$="" THEN 150
160 PRINT k$:IF k$<>"Y" THEN PRINT"Nothing written.":END
170 FOR t=0 TO 41
180 PRINT"Track";t;
190 CALL &4000,t:st=PEEK(&4003)
200 IF st=1 THEN 300
210 IF st THEN 400
220 PRINT"--";PEEK(&4004);"sectors from &";HEX$(PEEK(&4005),2);", written and read back"
230 NEXT
300 OUT &FA7E,0
310 IF t=0 THEN PRINT"-- the card's drive is empty":END
320 PRINT"-- the end of the disc":PRINT:PRINT t;"tracks copied, every one read back and checked."
330 END
400 OUT &FA7E,0:RESTORE 900:FOR i=1 TO st:READ m$:NEXT
410 PRINT:PRINT"Stopped: ";m$
420 PRINT"(sector &";HEX$(PEEK(&4006),2);", result";
430 FOR i=0 TO 6:PRINT" ";HEX$(PEEK(&4007+i),2);:NEXT:PRINT")"
440 END
900 DATA "no such track","a track this cannot copy (more than 9 sectors, or not 512 bytes)"
910 DATA "a read error on the card's drive","the disc in drive A is write-protected"
920 DATA "formatting failed","writing failed","the read-back did not match"
930 DATA "drive A is not ready (no disc?)","a bad CALL"
940 DATA "there is no disc controller for drive A at &FB7E"
950 DATA "the card's drive is not at &FBF6: VX on its USB console, or GO is off"
'''
lines = head.replace('{SUM}', str(sum(code))).replace('{END:X}', '%X' % (0x4000 + len(code)))
n = 1000
for i in range(0, len(code), 16):
    lines += '%d DATA %s\n' % (n, ','.join('%02X' % b for b in code[i:i + 16]))
    n += 10
lines += '%d DATA *\n' % n
out = os.path.join(here, 'DSKCOPY.BAS')
open(out, 'w').write(lines)
print(f'{out}: {len(code)} bytes of code, sum {sum(code)}, {n} the last line')
