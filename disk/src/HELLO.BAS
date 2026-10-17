10 REM LambdaSpeak AI -- SSA-1 allophone test
20 REM HH1 EH LL OW = "hello", spoken by the SP0256 emulation
30 OUT &FBEE,&E2 : REM authentic SSA-1 mode
40 FOR i=1 TO 4
50 READ a
60 IF (INP(&FBEE) AND 64)<>0 THEN 60 : REM wait until it can take one
70 OUT &FBEE,a
80 NEXT
90 DATA 27,7,45,53
