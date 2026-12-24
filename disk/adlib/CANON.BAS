10 ' CANON.BAS -- Pachelbel's Canon on the AdLib chip, 41 seconds
20 ' OPLAY.BIN streams CANON.OPL to &FFC4-&FFC7.  LambdaSpeak 4, GPL-3.
30 MEMORY &27FF
40 LOAD "OPLAY.BIN",&2800
50 LOAD "CANON.OPL",&2900
60 MODE 1:PRINT "Pachelbel's Canon":PRINT:PRINT "Bass, electric piano, strings, bells"
70 PRINT "and drums: 11 of the 18 channels.":PRINT:PRINT "Any key stops it."
80 CALL &2800
90 PRINT:PRINT "Done."
