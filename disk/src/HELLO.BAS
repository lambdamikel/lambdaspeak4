10 REM LambdaSpeak AI -- SSA-1 allophone test
20 REM HH1 EH LL OW PA5 = "hello", by the SP0256 emulation
25 REM The PA5 matters. A real SP0256 given an allophone
26 REM and left alone sustains it for ever -- no decay --
27 REM so a word with no pause after it rings on. This
28 REM program had four allophones and did exactly that.
29 REM A driver ends an utterance with a pause; so does this.
30 OUT &FBEE,&E2 : REM authentic SSA-1 mode
40 FOR i=1 TO 5
50 READ a
60 IF (INP(&FBEE) AND 64)<>0 THEN 60 : REM wait until it can take one
70 OUT &FBEE,a
80 NEXT
90 DATA 27,7,45,53,4
