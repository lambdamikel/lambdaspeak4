10 ' Merry Xmas 2026 from the LambdaSpeak AI Team
20 ' For a CPC with the LambdaSpeak AI card.  GPL-3.
30 MEMORY &1BFF
40 BORDER 0:INK 0,0:INK 1,26:MODE 1
50 LOCATE 9,12:PRINT "Snow is on its way ..."
60 LOAD "XMASDEMO.BIN",&1C00
70 MODE 0:CALL &1C00
80 CALL &BC02:MODE 1:BORDER 1
90 PRINT "Merry Xmas, and a happy 2027!":PRINT
