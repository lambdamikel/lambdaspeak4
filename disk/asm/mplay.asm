; MPLAY.BIN -- stream an Ultimate MIDI Card song to LambdaSpeak AI.
; LambdaSpeak 4, GPL-3.
;
; The song format is the Ultimate MIDI Card's own, from PLAYBACK.BAS on
; PLAYBCK1.DSK: pairs of [time delta][MIDI byte], the delta being 1/300 s
; ticks since the previous byte. Zero means "with the one before it", which
; is how a chord goes out -- only the bytes that must sound together are
; bursted.
;
; Two differences from the original, both deliberate:
;
;   * the original is assembled by MAXAM from inside PLAYBACK.BAS, so the
;     disc needs the MAXAM ROM. This is a plain binary, so it does not.
;
;   * the original stops on a delta of 255. ALF.BIN has no such byte
;     anywhere -- the data simply ends -- so it ran off into whatever
;     followed. This takes the end address instead, which works for any
;     song and is what BASIC pokes in below.
;
; MPLAY.BAS sets the card's MIDI mode before calling this; the mode is not
; this program's business, because all it does is write bytes to &FBEE and
; both modes take them the same way.
;
;   CALL &2800, with the song at &2900 and its end address at &2803.
;
;   build:  rasm mplay.asm -o MPLAY

    org #2800

    jp start                ; &2800
songend:
    dw 0                    ; &2803 -- MPLAY.BAS pokes the end address here
ptr:
    dw 0
cnt:
    db 0

SONG    equ #2900
PORT    equ #FBEE

KM_READ_CHAR    equ #BB09
KL_TIME_PLEASE  equ #BD0D
KL_TIME_SET     equ #BD10

start:
    ld hl,SONG
    ld (ptr),hl
    ld a,(hl)               ; the first delta
    ld (cnt),a
    call zerotime

loop:
    call KM_READ_CHAR       ; carry set means a key was waiting
    jr nc,notkey
    cp 'q'
    ret z
    cp 'Q'
    ret z
notkey:
    call KL_TIME_PLEASE     ; DEHL; HL is the part that moves
    ld a,(cnt)
    ld e,a
    ld d,0
    or a                    ; clear carry before sbc
    sbc hl,de
    jr c,loop               ; the delta has not elapsed yet

    ld hl,(ptr)
    inc hl
    ld a,(hl)               ; the MIDI byte
    ld bc,PORT
    out (c),a
    inc hl                  ; now at the next pair's delta
    ld (ptr),hl

    ld de,(songend)         ; past the end?
    push hl
    or a
    sbc hl,de
    pop hl
    jr nc,done

    ld a,(hl)               ; preload the next delta
    ld (cnt),a
    call zerotime
    jr loop

done:
    ret

zerotime:
    ld de,0
    ld hl,0
    jp KL_TIME_SET
