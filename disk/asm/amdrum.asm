; AMDRUM.BIN -- does &FFxx reach the DAC?  LambdaSpeak 4, GPL-3.
;
; Amdrum was a DMA-less 8-bit DAC: the CPC writes one PCM sample per OUT to
; &FFxx and the sample rate is however fast the Z80 can be bothered to do it.
; There is no handshake, no status byte and nothing to poll -- which makes it
; the one protocol on this card that cannot be tested by reading anything.
; Either you hear it or you do not.
;
; This has to be machine code. A BASIC OUT loop manages about a kilohertz,
; which is below any usable sample rate, and unevenly.
;
; A sawtooth is the right shape for a first test: every write is a different
; value and all 256 of them appear, so a stuck or shorted data bit shows up
; as a buzz or a missing octave rather than hiding behind a tone that only
; ever uses two levels. Three pitches then a rising sweep, so a wrong sample
; rate is obvious by ear -- the sweep should climb smoothly, not step.
;
;   CALL &2800.  &2803 = inner delay (the sample rate), &2804 = samples per
;   note. AMDRUM.BAS pokes those and times the call to report the rate.
;
;   build:  rasm amdrum.asm -o AMDRUM

    org #2800

PORT    equ #FBEE               ; the card's control port
DAC     equ #FF00               ; &FFxx: one write, one sample
MODE_AM equ #E3                 ; Amdrum mode

    jp start                    ; #2800
dly:
    db 18                       ; #2803  djnz count between samples
nsmp:
    dw 6000                     ; #2804  samples per note

start:
    ld bc,PORT                  ; the real Amdrum needed no mode select;
    ld a,MODE_AM                ; this card does, because one firmware has
    out (c),a                   ; to be all of the cards it imitates
    ld b,0
settle:
    djnz settle

    ld d,4
    ld hl,(nsmp)
    call tone
    ld d,5
    ld hl,(nsmp)
    call tone
    ld d,6
    ld hl,(nsmp)
    call tone

    ld d,1                      ; and a sweep, to hear the rate hold steady
sweep:
    push de
    ld hl,300
    call tone
    pop de
    inc d
    ld a,d
    cp 20
    jr nz,sweep

    ld bc,DAC                   ; leave the DAC centred, not at a DC offset
    ld a,#80
    out (c),a
    ret

; D = step per sample (the pitch), HL = how many samples.
; E carries the sawtooth; A is scratch; B is the delay counter.
tone:
    ld e,0
next:
    ld a,e
    ld bc,DAC
    out (c),a
    ld a,(dly)
    ld b,a
hold:
    djnz hold
    ld a,e
    add a,d
    ld e,a
    dec hl
    ld a,h
    or l
    jr nz,next
    ret
