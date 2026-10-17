10 REM LambdaSpeak AI -- DECtalk speaks English
20 OUT &FBEE,&EE : REM DECtalk mode
30 a$="HELLO MICHAEL. I AM LAMBDA SPEAK A I."
40 FOR i=1 TO LEN(a$)
50 OUT &FBEE,ASC(MID$(a$,i,1))
60 NEXT
70 OUT &FBEE,13 : REM carriage return flushes and speaks
