10 REM HAL 9000, by way of DECtalk
20 REM The LambdaSpeak 3 firmware carried these as text, not as samples
30 REM (src/atmega644-20pu/HAL9000_defines.h), which is why they still work
40 REM on a card with no kit uploaded.
50 MODE 1
60 PRINT "HAL 9000":PRINT
70 PRINT "1 .. 7 speak a line"
80 PRINT "x quits":PRINT
90 OUT &FBEE,&EE : REM DECtalk mode
100 GOSUB 500
110 a$=INKEY$:IF a$="" THEN 110
120 IF a$="x" THEN PRINT "Goodbye.":END
130 IF a$<"1" OR a$>"7" THEN 110
140 n=ASC(a$)-48
150 IF n=1 THEN s$="All systems are functional."
160 IF n=2 THEN s$="I'm sorry, Dave. I'm afraid I can't do that."
170 IF n=3 THEN s$="Affirmative, Dave. I read you."
180 IF n=4 THEN s$="Dave, this conversation can serve no purpose anymore. Goodbye."
190 IF n=5 THEN s$="It can only be attributable to human error."
200 IF n=6 THEN s$="The 9000 series is the most reliable computer ever made."
210 IF n=7 THEN s$="I am putting myself to the fullest possible use. Which is all, I think, that any conscious entity can ever hope to do."
220 PRINT:PRINT s$
230 GOSUB 600
240 GOTO 110
500 REM the introduction
510 s$="Good afternoon, gentlemen. I am a Lambda Speak A I. I became operational at the Lambda Speak plant in Palo Alto, California, in October 2026. My instructor was Doctor Wessel."
520 PRINT s$:GOSUB 600
530 RETURN
600 REM send it a character at a time; a carriage return speaks it
610 FOR i=1 TO LEN(s$)
620 OUT &FBEE,ASC(MID$(s$,i,1))
630 NEXT
640 OUT &FBEE,13
650 RETURN
