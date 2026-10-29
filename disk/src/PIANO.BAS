10 REM LambdaSpeak AI -- put a piano back in the sample store
20 REM
30 REM |PIANO with no argument plays sample 1, so sample 1 should be a
40 REM piano. This puts one there, which is what you want after GHOST.BAS
50 REM has filled the store with a film sample, or after |PCMERASE has
60 REM emptied it altogether.
70 REM
80 REM PIANO.WAV is synthesised, not recorded -- tools/mkpiano.py builds
90 REM it, so it is ours to ship. Additive synthesis of a struck string:
100 REM sixteen partials, each decaying faster than the one below it, which
110 REM is what makes a piano darken as it rings instead of droning like
120 REM an organ. Two strings a fraction apart for the slow beating, a
130 REM stiff-string stretch on the upper partials, and six milliseconds
140 REM of noise for the hammer.
150 REM
160 REM 32 pages at 140-171, which leaves the drum kit on the low pages
170 REM and GHOST.BAS's sample 2 at 180-247. Both can live there at once.
180 REM
190 REM |PCMERASE wipes the drum kit too. DRUMUP.BAS puts one back, or
200 REM press 'k' on the card's USB console.
210 MODE 1
220 p=140:n=32:r=128:s=1
230 PRINT "LambdaSpeak AI -- a piano for sample";s:PRINT
240 PRINT "1  upload it  (once; it stays in flash)"
250 PRINT "2  middle C"
260 PRINT "3  an octave either side"
270 PRINT "4  a chord"
280 PRINT "5  play it from the keyboard"
290 PRINT "q  quit":PRINT
300 k$=INKEY$:IF k$="" THEN 300
310 IF k$="q" THEN |RESET:END
320 IF k$="1" THEN GOSUB 1000
330 IF k$="2" THEN GOSUB 2000
340 IF k$="3" THEN GOSUB 3000
350 IF k$="4" THEN GOSUB 4000
360 IF k$="5" THEN GOSUB 5000
370 GOTO 300
1000 REM -- into the card's flash, and described to note mode
1010 PRINT:PRINT "MEMORY &3FFF, then LOAD 16384 bytes to &4000 ..."
1020 MEMORY &3FFF
1030 LOAD "PIANO.WAV",&4000
1040 PRINT "|PCMUP,";p;",";n;",&4000 ..."
1050 |PCMUP,p,n,&4000
1060 PRINT "|PCMDEF,";s;",";p;",";n;",";r;",60"
1070 |PCMDEF,s,p,n,r,60
1080 PRINT "Stored. Give it a second to reach flash, then"
1090 PRINT "|PIANO on its own will find it after any reset."
1100 RETURN
2000 PRINT:PRINT "|HIT,1,";s;",60,100 -- the note it was recorded at"
2010 |PCMDEF,s,p,n,r,60
2020 |HIT,1,s,60,100
2030 RETURN
3000 PRINT:PRINT "notes 48, 60 and 72"
3010 |PCMDEF,s,p,n,r,60
3020 |HIT,1,s,48,100:GOSUB 8000
3030 |HIT,2,s,60,100:GOSUB 8000
3040 |HIT,3,s,72,100
3050 RETURN
4000 REM -- C major seventh, one voice per note, all of it sustaining
4010 PRINT:PRINT "60, 64, 67, 71 -- four voices at once"
4020 |PCMDEF,s,p,n,r,60
4030 |HIT,1,s,60,100
4040 |HIT,2,s,64,90
4050 |HIT,3,s,67,90
4060 |HIT,4,s,71,80
4070 RETURN
5000 PRINT:PRINT "|PIANO -- cursor keys transpose, SPACE returns."
5010 |PCMDEF,s,p,n,r,60
5020 |PIANO
5030 RETURN
8000 FOR t=1 TO 300:NEXT:RETURN
