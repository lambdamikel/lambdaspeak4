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
    jp z,done               ; quitting must silence it too, not just ret
    cp 'Q'
    jp z,done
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

;  The song is over -- but ALF.BIN ends with notes still sounding, and it has
;  no end marker of any kind, so there is nothing in the data that could have
;  turned them off. The original player ran past the end into whatever
;  followed memory, which is one way to find a note-off and not a good one.
;
;  So send All Notes Off (controller 123) on all sixteen channels, then All
;  Sound Off (controller 120) to cut anything still in its release. Both are
;  standard MIDI and cost 96 bytes, about 30 ms of wire time.
;
;  No byte here is &FF, which matters: in serial mode &FF introduces a
;  command and would eat the byte after it.
done:
    ld b,0
alloff:
    ld a,#B0
    or b
    call putb                   ; control change, channel b
    ld a,#7B
    call putb                   ; 123 = all notes off
    xor a
    call putb
    ld a,#B0
    or b
    call putb
    ld a,#78
    call putb                   ; 120 = all sound off
    xor a
    call putb
    inc b
    ld a,b
    cp 16
    jr nz,alloff
    ret

;  Preserves BC, because the caller keeps the channel number in B and
;  `out (c),a` needs BC for the port. Without the push/pop the first write
;  destroyed the counter, the loop never reached 16, and the program ran
;  away -- taking the note-offs it was in the middle of sending with it.
putb:
    push bc
    ld bc,PORT
    out (c),a
    pop bc
    ret

zerotime:
    ld de,0
    ld hl,0
    jp KL_TIME_SET
