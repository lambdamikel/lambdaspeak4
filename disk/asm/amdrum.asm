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

    jp start                    ; #2800  play it, interrupts off
dly:
    db 16                       ; #2803  djnz count between samples
nsmp:
    dw 6000                     ; #2804  samples per note
    jp calib                    ; #2806  one pass with interrupts ON, to time

;  Interrupts off while it plays, and this is the whole difference between
;  rough and clean.
;
;  The CPC takes an interrupt 300 times a second. Each one stretches whichever
;  sample period it lands in, so the rate is modulated at 300 Hz and a DAC
;  stream comes out gritty -- audibly so on a sawtooth, which has no quiet
;  part to hide it in. The period Amdrum software disabled them too; it had no
;  choice either.
;
;  The cost is that TIME stops, because the same interrupt drives it. So the
;  rate cannot be measured during a clean pass, and `calib` below exists to be
;  called separately with interrupts left on: same loop, same delay, timeable,
;  and its roughness does not matter because nobody is listening to a
;  measurement.
start:
    di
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
    ei
    ret

;  Timing pass: interrupts stay as the caller left them, so TIME advances and
;  BASIC can divide. 6000 samples is about a third of a second, which is a
;  hundred ticks of the 300 Hz clock -- enough resolution to trust.
calib:
    ld d,4
    ld hl,(nsmp)
    call tone
    ld bc,DAC
    ld a,#80
    out (c),a
    ret

; D = step per sample (the pitch), HL = how many samples.
; E carries the sawtooth; A is scratch; B is the delay counter.
;  Quarter amplitude, centred on 128.
;
;  The first version wrote the sawtooth across the full 0..255. The PWM wrap
;  is 255 with 128 as silence, so that is the loudest signal the card can
;  physically make, sustained -- harsher than any real drum sample, which
;  decays, and it distorted through an analog chain trimmed for speech. Two
;  shifts give 0..63 and +96 centres it, so it swings 96..159: clearly
;  audible, nowhere near the rails, and every value still distinct so a stuck
;  data bit is still visible as a wrong pitch.
tone:
    ld e,0
next:
    ld a,e
    srl a
    srl a
    add a,96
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
