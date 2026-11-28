; DSKCOPY.BIN -- copy the disc in LambdaSpeak AI's drive onto a real disc in
; drive A, one track a call, straight from one disc controller to the other.
; LambdaSpeak 4, GPL-3.
;
; The card's drive -- the Vortex drive at &FBF6/&FBF7, which the 664/6128
; firmware always is and the 464 firmware becomes with VX -- is read with the
; controller's own commands. No DOS is involved, so any format comes across:
; DATA, SYSTEM, IBM, whatever ids a track carries, in the order they pass the
; head (the card answers READ ID round the track). Drive A of the machine's
; own controller (&FB7E/&FB7F: a 664 or 6128's built-in drive, or a 464's
; DDI-1) gets each track formatted with those same ids, written, and read
; back against the copy.
;
;   CALL &4000,t      copy track t (head 0). Then PEEK(&4003):
;                       0 done            1 no such track on the card's disc
;                       2 a track this cannot copy (over 9 sectors, or not
;                         512 bytes a sector)
;                       3 read error on the card's drive
;                       4 drive A's disc is write-protected
;                       5 format failed   6 write failed
;                       7 the read-back did not match
;                       8 drive A not ready (no disc?)   9 called wrongly
;                      10 no disc controller for drive A at &FB7E
;                      11 the card's drive is not at &FBF6 (VX, or GO off)
;                     &4004 sectors on the track, &4005 its first id,
;                     &4006 the sector that failed, &4007-&400D the last
;                     result bytes. The track goes through &4600-&57FF.
;
; Interrupts are off for the whole call: nothing else may touch either
; controller while a track is in flight, and drive A has to be fed a byte
; every 32 us. The motor is switched on and left on; DSKCOPY.BAS switches it
; off at the end.
;
;   build:  rasm dskcopy.asm -o DSKCOPY      then  python3 dskcopy_bas.py

    org #4000

    include "dskcopy_core.inc"
