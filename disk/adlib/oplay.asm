; OPLAY.BIN -- stream a list of OPL3 register writes to &FFC4-&FFC7.
; LambdaSpeak 4, GPL-3.
;
; The stream, from its first byte:
;
;     delay            1/300 s since the last event; 255 ends the song
;     n, n x (reg,val) writes to &FFC4/&FFC5, an AdLib's registers
;     n, n x (reg,val) writes to &FFC6/&FFC7, an OPL3's second bank
;
; Times add up from the start, so a long event delays nothing after it.
; Any key stops it. It uses ports and the firmware's clock only, so it plays
; on anything with an OPL3 there, not just this card.
;
;   CALL &2800, with the song's address at &2803 (&2900 unless changed).
;
;   build:  see mkadlib.py

    org #2800

KM_READ_CHAR    equ #BB09
KL_TIME_PLEASE  equ #BD0D

    jp start                ; &2800
song:
    dw #2900                ; &2803
ptr:
    dw 0
target:
    dw 0

start:
    call KL_TIME_PLEASE     ; DEHL; the low half is enough: 218 s a turn
    ld (target),hl
    ld hl,(song)
    ld (ptr),hl
next:
    ld hl,(ptr)
    ld a,(hl)
    inc a
    jr z,done
    dec a
    inc hl
    ld (ptr),hl
    ld e,a
    ld d,0
    ld hl,(target)
    add hl,de
    ld (target),hl
wait:
    call KM_READ_CHAR       ; carry: a key
    jr c,done
    call KL_TIME_PLEASE
    ld de,(target)
    or a
    sbc hl,de
    bit 7,h                 ; now - target < 0: not yet
    jr nz,wait
    ld hl,(ptr)
    ld bc,#FFC4
    call regs
    ld bc,#FFC6
    call regs
    ld (ptr),hl
    jr next

;  HL -> n and the pairs; BC the register port, the data port one above
regs:
    ld e,(hl)
    inc hl
    inc e
pair:
    dec e
    ret z
    ld a,(hl)
    out (c),a
    inc hl
    inc c
    ld a,(hl)
    out (c),a
    inc hl
    dec c
    jr pair

;  Every key off, both banks, and the drums. The notes die away by themselves.
done:
    ld bc,#FFC4
    call quiet
    ld bc,#FFC6
quiet:
    ld a,#B0
key:
    call zero
    inc a
    cp #B9
    jr nz,key
    ld a,#BD
zero:
    out (c),a
    inc c
    ld d,0
    out (c),d
    dec c
    ret
