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

    jp start                ; &4000
status: db 0                ; &4003
count:  db 0                ; &4004
firstr: db 0                ; &4005
badr:   db 0                ; &4006
rbuf:    ds 7                ; &4007-&400D

CARD    equ #FBF6           ; the card's drive: status here, data at +1
OWN     equ #FB7E           ; drive A's controller: status here, data at +1
MOTOR   equ #FA7E
BUF     equ #4600           ; 9 sectors of 512: &4600-&57FF
MAXSEC  equ 9

fdc:    dw 0                ; the controller being talked to
trk:    db 0
opc:    db 0
idp:    dw 0
bufp:   dw 0
left:   db 0
tries:  dw 0
xvec:   dw 0                ; the execution phase pass() runs
cmdbuf: ds 9

start:
    cp 1
    jr z,go
    ld a,9
    ld (status),a
    ret
go:
    ld a,(ix+0)
    ld (trk),a
    di
    xor a
    ld (status),a
    ld (count),a
    ld (firstr),a
    ld (badr),a

    ; ---- the card's drive: which sectors this track has, then their data
    ld hl,CARD
    ld (fdc),hl
    call results            ; anything left over from before
    ld a,(trk)
    call seek
    jr z,c1
    ld a,1                  ; no disc in the card's drive
    ld (status),a
    jr fin
c1:
    call readids
    jr nz,fin
    ld hl,xread
    ld (xvec),hl
    ld a,#46                ; READ DATA
    call pass
    jr z,c2
    ld a,3
    ld (status),a
    jr fin

    ; ---- drive A: format the track with the same ids, write, read back
c2:
    ld hl,OWN
    ld (fdc),hl
    call results
    call ready
    jr nz,fin
    ld a,(trk)
    or a
    jr nz,c3
    call recal              ; track 0: start from a known place
    jr nz,nodrv
    ld b,100                ; and give the motor a full second
c2w:
    push bc
    call wait10
    pop bc
    djnz c2w
c3:
    ld a,(trk)
    call seek
    jr nz,nodrv
    call wait10             ; let the head settle
    call wait10
    call format
    jr nz,fin
    ld hl,xwrite
    ld (xvec),hl
    ld a,#45                ; WRITE DATA
    call pass
    jr z,c4
    ld a,(rbuf+1)
    and 2                   ; NW: not writable
    ld a,4
    jr nz,c3s
    ld a,6
c3s:
    ld (status),a
    jr fin
c4:
    ld hl,xverify
    ld (xvec),hl
    ld a,#46
    call pass
    jr z,fin
    ld a,7
    ld (status),a
fin:
    ei
    ret
nodrv:
    ld a,8
    ld (status),a
    jr fin

; ---- one command on every sector of the track -----------------------------
; A = opcode, (xvec) = the execution phase. Z if every sector went through;
; NZ with (badr) set if one did not.
pass:
    ld (opc),a
    ld hl,IDS
    ld (idp),hl
    ld hl,BUF
    ld (bufp),hl
    ld a,(count)
    ld (left),a
ps1:
    call rwcmd
    ld hl,(bufp)
    ld d,0                  ; xverify's mismatch flag
    call xcall
    push de
    call results
    pop de
    ld a,d
    or a
    jr nz,psbad
    call resok
    jr nz,psbad
    ld hl,(idp)
    ld de,4
    add hl,de
    ld (idp),hl
    ld hl,(bufp)
    ld de,512
    add hl,de
    ld (bufp),hl
    ld hl,left
    dec (hl)
    jr nz,ps1
    xor a
    ret
psbad:
    ld hl,(idp)
    inc hl
    inc hl
    ld a,(hl)
    ld (badr),a
    ld a,1
    or a
    ret

xcall:                      ; jump to (xvec) with HL intact
    push hl
    ld hl,(xvec)
    ex (sp),hl
    ret

; READ DATA or WRITE DATA for the sector at (idp): C H R N, EOT = R
rwcmd:
    ld a,(opc)
    ld (cmdbuf),a
    xor a
    ld (cmdbuf+1),a         ; drive 0, head 0
    ld hl,(idp)
    ld de,cmdbuf+2
    ld bc,4
    ldir
    ld a,(cmdbuf+4)
    ld (cmdbuf+6),a
    ld a,#2A
    ld (cmdbuf+7),a
    ld a,#FF
    ld (cmdbuf+8),a
    ld hl,cmdbuf
    ld e,9
    jp send

; Z if the result says the command worked. Without a TC line a CPC ends every
; read and write by running off the end of the track: ST0 abnormal with only
; EN in ST1 is the normal end.
resok:
    ld a,(rbuf)
    and #C0
    ret z
    cp #40
    ret nz
    ld a,(rbuf+1)
    cp #80
    ret nz
    ld a,(rbuf+2)
    or a
    ret

; ---- the card's drive: the track's ids, in the order they pass the head ----
readids:
    ld hl,IDS
    ld (idp),hl
    xor a
    ld (count),a
ri1:
    ld a,#4A                ; READ ID
    ld (cmdbuf),a
    xor a
    ld (cmdbuf+1),a
    ld hl,cmdbuf
    ld e,2
    call send
    call results
    ld a,(rbuf)
    and #C0
    jr z,ri2
    ld a,(count)
    or a
    jr nz,riend
    ld a,1                  ; no track here: the end of the disc
    ld (status),a
    or a
    ret
ri2:
    ld a,(count)
    or a
    jr z,riadd
    ld hl,IDS               ; back round to the first id?
    ld de,rbuf+3
    ld b,4
ric:
    ld a,(de)
    cp (hl)
    jr nz,riadd
    inc hl
    inc de
    djnz ric
    jr riend
riadd:
    ld a,(count)
    cp 18
    jr nc,ribad
    ld hl,rbuf+3
    ld de,(idp)
    ld bc,4
    ldir
    ld (idp),de
    ld hl,count
    inc (hl)
    jr ri1
riend:
    ld a,(count)
    cp MAXSEC+1
    jr nc,ribad
    ld b,a
    ld hl,IDS+3
rin:
    ld a,(hl)
    cp 2                    ; 512 bytes
    jr nz,ribad
    inc hl
    inc hl
    inc hl
    inc hl
    djnz rin
    ld a,(IDS+2)
    ld (firstr),a
    xor a
    ret
ribad:
    ld a,2
    ld (status),a
    or a
    ret

; ---- drive A ---------------------------------------------------------------
format:
    ld a,#4D                ; FORMAT TRACK, MFM
    ld (cmdbuf),a
    xor a
    ld (cmdbuf+1),a
    ld a,2
    ld (cmdbuf+2),a         ; N
    ld a,(count)
    ld (cmdbuf+3),a         ; SC
    ld a,#52
    ld (cmdbuf+4),a         ; the gap AMSDOS formats with
    ld a,#E5
    ld (cmdbuf+5),a         ; filler
    ld hl,cmdbuf
    ld e,6
    call send
    ld hl,IDS               ; the ids, four bytes a sector
    call xwrite
    call results
    ld a,(rbuf+1)
    and 2
    jr nz,fmwp
    ld a,(rbuf)
    and #C0
    ret z
    ld a,5
    ld (status),a
    or a
    ret
fmwp:
    ld a,4
    ld (status),a
    or a
    ret

ready:                      ; motor on; Z once drive A says it is ready
    ld bc,MOTOR
    ld a,1
    out (c),a
    ld hl,0
    ld (tries),hl
rd1:
    ld a,#04                ; SENSE DRIVE STATUS
    ld (cmdbuf),a
    xor a
    ld (cmdbuf+1),a
    ld hl,cmdbuf
    ld e,2
    call send
    call results
    ld a,(rbuf)
    and #20                 ; RY
    jr nz,rdok
    call wait10
    ld hl,(tries)
    inc hl
    ld (tries),hl
    ld a,l
    cp 250
    jr c,rd1
    ld a,8
    ld (status),a
    or a
    ret
rdok:
    ld hl,(tries)
    ld a,h
    or l
    ret z                   ; ready straight away
    ld b,40                 ; it has only just spun up: a little more
rd2:
    push bc
    call wait10
    pop bc
    djnz rd2
    xor a
    ret

; ---- either controller -----------------------------------------------------
seek:                       ; A = cylinder
    push af
    call clrint
    pop af
    ld (cmdbuf+2),a
    ld a,#0F
    ld (cmdbuf),a
    xor a
    ld (cmdbuf+1),a
    ld hl,cmdbuf
    ld e,3
    call send
    jr sense
recal:
    call clrint
    ld a,#07
    ld (cmdbuf),a
    xor a
    ld (cmdbuf+1),a
    ld hl,cmdbuf
    ld e,2
    call send
sense:                      ; wait for the seek to end; Z if it ended well
    ld hl,0
    ld (tries),hl
se1:
    ld hl,(tries)
    inc hl
    ld (tries),hl
    ld a,h
    cp #40
    jr nc,sebad
    ld a,#08                ; SENSE INTERRUPT STATUS
    ld (cmdbuf),a
    ld hl,cmdbuf
    ld e,1
    call send
    call results
    ld a,(rbuf)
    cp #80                  ; nothing to report yet
    jr z,se1
    and #20                 ; not a seek ending
    jr z,se1
    ld a,(rbuf)
    and #F8                 ; normal, seek end, no equipment check, ready
    cp #20
    ret
sebad:
    ld a,1
    or a
    ret

clrint:                     ; collect any interrupt still pending (a drive's
    ld d,8                  ; ready line changing, an earlier seek), so the
ci1:                        ; next SENSE INT answers for our own seek
    ld a,#08
    ld (cmdbuf),a
    ld hl,cmdbuf
    ld e,1
    push de
    call send
    call results
    pop de
    ld a,(rbuf)
    cp #80
    ret z
    dec d
    jr nz,ci1
    ret

send:                       ; HL = the bytes, E = how many
    ld bc,(fdc)
sd1:
    in a,(c)
    add a,a
    jr nc,sd1               ; RQM
    add a,a
    jr c,sdin               ; it has a byte for us first
    inc c
    ld a,(hl)
    out (c),a
    dec c
    inc hl
    call tick
    dec e
    jr nz,sd1
    ret
sdin:
    inc c
    in a,(c)
    dec c
    call tick
    jr sd1

results:                    ; the result phase into rbuf, at most 7 bytes kept
    ld hl,rbuf
    ld e,7
    ld bc,(fdc)
rs1:
    in a,(c)
    jp p,rs1                ; RQM
    and #40
    ret z                   ; it wants a command again: that was all
    inc c
    in a,(c)
    dec c
    inc e
    dec e
    jr z,rs2
    ld (hl),a
    inc hl
    dec e
rs2:
    call tick
    jr rs1

tick:                       ; a moment for the status to settle
    push af
    ld a,6
tk1:
    dec a
    jr nz,tk1
    pop af
    ret

wait10:                     ; about 10 ms
    ld bc,1250
w1:
    dec bc
    ld a,b
    or c
    jr nz,w1
    ret

; ---- execution phases: HL = the buffer; no time to spare in these ----------
xread:
    ld bc,(fdc)
xr1:
    in a,(c)
    jp p,xr1
    and #20
    ret z
    inc c
    in a,(c)
    dec c
    ld (hl),a
    inc hl
    jr xr1

xwrite:
    ld bc,(fdc)
xw1:
    in a,(c)
    jp p,xw1
    and #20
    ret z
    inc c
    ld a,(hl)
    out (c),a
    dec c
    inc hl
    jr xw1

xverify:                    ; D becomes 1 on the first byte that differs
    ld bc,(fdc)
xv1:
    in a,(c)
    jp p,xv1
    and #20
    ret z
    inc c
    in a,(c)
    dec c
    cp (hl)
    jr z,xv2
    ld d,1
xv2:
    inc hl
    jr xv1

IDS:    ds 18*4             ; the track's ids, C H R N each

    assert $ <= BUF
