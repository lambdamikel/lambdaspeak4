10 REM LambdaSpeak AI -- watch the status byte
20 REM bit 7 = idle, bit 6 = cannot accept another allophone
30 PRINT HEX$(INP(&FBEE),2);" ";
40 GOTO 30
