10 REM LambdaSpeak AI -- type anything, hear it spoken
20 OUT &FBEE,&EE
30 LINE INPUT "Say: ";a$
40 IF a$="" THEN END
50 FOR i=1 TO LEN(a$)
60 OUT &FBEE,ASC(MID$(a$,i,1))
70 NEXT
80 OUT &FBEE,13
90 GOTO 30
