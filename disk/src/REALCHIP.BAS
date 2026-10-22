10 REM Reference recording for the real SP0256-AL2
20 REM Runs on LambdaSpeak 3 with the chip fitted, and on LambdaSpeak AI,
30 REM so the two can be compared like with like. &E2 is the authentic
40 REM SSA-1 SP0 mode on both.
50 REM
60 REM Nothing is written to the port during the gaps, which is the whole
70 REM point: what the chip does when left alone after one allophone is
80 REM what we are trying to find out.
90 MODE 1
100 PRINT "SP0256-AL2 reference"
110 PRINT "Record the line output, then stop.":PRINT
120 OUT &FBEE,&E2
130 FOR i=1 TO 50:CALL &BD19:NEXT
140 REM Three clicks, a fifth of a second apart, to find the start of the
150 REM recording and to measure the tape speed against the 1/50 s flyback.
160 PRINT "marker"
170 FOR k=1 TO 3
180 OUT &FBEE,28
190 FOR i=1 TO 10:CALL &BD19:NEXT
200 NEXT
210 FOR i=1 TO 100:CALL &BD19:NEXT
220 DIM a(3),n$(3)
230 a(0)=7:n$(0)="EH end"
240 a(1)=12:n$(1)="IH sit"
250 a(2)=24:n$(2)="AA hot"
260 a(3)=53:n$(3)="OW beau"
270 REM Each allophone three times, two seconds apart exactly: 100 flybacks.
280 FOR r=1 TO 3
290 PRINT "pass";r
300 FOR i=0 TO 3
310 PRINT "  ";a(i);" ";n$(i)
320 OUT &FBEE,a(i)
330 FOR t=1 TO 100:CALL &BD19:NEXT
340 NEXT
350 NEXT
355 OUT &FBEE,4 : REM PA5, or the last allophone rings on
360 PRINT:PRINT "done - stop the recording"
370 END
