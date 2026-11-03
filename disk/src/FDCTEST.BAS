10 REM Drive the card's disc controller by hand -- no disc ROM involved.
20 REM &FB7E status: bit7 RQM a byte can move, bit6 DIO 1=controller talks,
30 REM bit5 EXM execution phase, bit4 CB command running.  &FB7F = data.
40 MODE 2:PRINT "FDC by hand -- needs a DSK loaded and GO pressed":PRINT
50 a=&4A:GOSUB 600:IF e THEN 400
60 a=0:GOSUB 600:IF e THEN 400
70 GOSUB 700:PRINT "READ ID  ST0 ST1 ST2 C H R N = ";r$
80 RESTORE 300
90 FOR i=1 TO 9:READ a:GOSUB 600:NEXT:IF e THEN 400
100 n=0:s$="":t=0
110 t=t+1:IF t>30000 THEN PRINT "stalled after";n;"bytes":GOTO 150
120 w=INP(&FB7E):IF (w AND 32)=0 THEN 150
130 IF (w AND 128)=0 THEN 110
140 b=INP(&FB7F):n=n+1:t=0:IF n<17 THEN s$=s$+HEX$(b,2)+" "
145 GOTO 110
150 GOSUB 700
160 PRINT "READ DATA  bytes =";n;" (want 512)"
170 PRINT "           first 16 = ";s$
180 PRINT "           result   = ";r$
190 PRINT:PRINT "40 80 00 is a normal one-sector read. The 16 bytes are a"
200 PRINT "user number then an 8+3 name, so they should be readable."
210 END
300 DATA &66,0,0,0,&C1,2,&C1,&2A,&FF
400 PRINT:PRINT "gave up -- status reads ";HEX$(INP(&FB7E),2):END
600 REM send the byte in a once the controller is listening
610 e=0:t=0
620 t=t+1:IF t>20000 THEN e=1:RETURN
630 w=INP(&FB7E):IF (w AND 192)<>128 THEN 620
640 OUT &FB7F,a:RETURN
700 REM take result bytes for as long as a command is running
710 r$="":t=0
720 t=t+1:IF t>60000 THEN RETURN
730 w=INP(&FB7E):IF (w AND 16)=0 THEN RETURN
740 IF (w AND 192)<>192 THEN 720
750 r$=r$+HEX$(INP(&FB7F),2)+" ":t=0:GOTO 720
