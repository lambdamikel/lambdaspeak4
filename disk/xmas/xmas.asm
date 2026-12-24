; XMAS.BIN -- Merry Xmas from the LambdaSpeak AI Team, 2026.  LambdaSpeak 4, GPL-3.
;
; For a 64K CPC with the LambdaSpeak AI card: the Canon on the card's OPL3
; (&FFC4-&FFC7), DECtalk speaking over it (&FBEE), and a snowy night in mode 0.
;
; It takes the machine over: its own 300 Hz interrupt plays the music, so the
; beat never depends on how much snow is falling, and everything that moves is
; done once a frame. The clean picture stays at &4000, the screen is at &C000:
; the same address but for bit 15, which is how things are wiped.
;
; &1C00-&7FFF, entry &1C00; any key returns to BASIC. mkxmas.py builds it and
; writes xmas.inc: tables, sprites, the song, the text and what is said when.

    org #1C00
    include 'consts.inc'

FAR     equ 24                  ; snowflakes: one line, grey; half of them each frame
MID     equ 22                  ; two lines, white
NEAR    equ 9                   ; two pixels by four lines
LANE    equ 53                  ; the sleigh's top line
SW      equ 21                  ; its width in bytes, one of them empty
SH      equ 13
FLOOR   equ 178

    jp start

; ---------------------------------------------------------------- interrupt
irq:
    push af
    push bc
    push de
    push hl
    ld b,#F5
    in a,(c)
    rra
    jr nc,novs
    ld a,1
    ld (frame),a
novs:
    ld hl,(mwait)
    dec hl
    ld (mwait),hl
    ld a,h
    or l
    call z,event
    ld hl,lticks                ; the half-beat: 90 ticks, 0.3 s
    dec (hl)
    jr nz,irqx
    ld (hl),90
    ld hl,beat
    inc (hl)
irqx:
    pop hl
    pop de
    pop bc
    pop af
    ei
    ret

;  One event of the song, or several at the same time. (mptr) is behind the delay.
event:
    ld hl,(mptr)
    ld a,(ended)
    or a
    jr nz,again
    ld bc,#FFC4
    call regs
    ld bc,#FFC6
    call regs
    ld a,(hl)                   ; the next delay
    inc hl
    ld (mptr),hl
    or a
    jr z,event
    cp 255
    jr z,over
    ld l,a
    ld h,0
    ld (mwait),hl
    ret
over:
    call silence
    ld a,1
    ld (ended),a
    ld hl,1500                  ; five seconds of snow alone, then again
    ld (mwait),hl
    ret
again:
    xor a
    ld (ended),a
    ld (beat),a
    ld (said),a
    ld a,90
    ld (lticks),a
    ld hl,song+1
    ld (mptr),hl
    jr event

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

silence:                        ; every key off, both banks, and the drums
    ld bc,#FFC4
    call quiet
    ld bc,#FFC6
quiet:
    ld a,#B0
keyoff:
    call zero
    inc a
    cp #B9
    jr nz,keyoff
    ld a,#BD
zero:
    out (c),a
    inc c
    ld d,0
    out (c),d
    dec c
    ret

; ------------------------------------------------------------------- set up
start:
    di
    push ix
    push iy
    ld bc,#7F8C                 ; both ROMs off, mode 0: BASIC's lies over the screen
    out (c),c
    ld hl,black
    call setinks
    ld hl,(#38)
    ld (old38),hl
    ld a,(#3A)
    ld (old38+2),a
    ;  The CPC's own letters, from its lower ROM. That ROM hides this program
    ;  while it is on, so the copying is done by a few bytes on the screen,
    ;  which is black.
    ld hl,fontcopy
    ld de,#C000
    ld bc,fontend-fontcopy
    ldir
    call #C000
    ld hl,#4000                 ; the picture
    ld de,#C000
    ld bc,#4000
    ldir
    call seed

    ld a,#C3
    ld (#38),a
    ld hl,irq
    ld (#39),hl
    ld bc,#FBEE                 ; DECtalk, please
    ld a,#EE
    out (c),a
    ei

    ld b,25                     ; let RETURN be let go of, and the card answer
settle:
    push bc
    call sync
    pop bc
    djnz settle
    ld hl,dim
    call setinks
    ld b,8
fade:
    push bc
    call sync
    pop bc
    djnz fade
    ld hl,full
    call setinks
    di
    ld hl,song+1                ; and now the music
    ld (mptr),hl
    ld hl,1
    ld (mwait),hl
    ld a,90
    ld (lticks),a
    xor a
    ld (beat),a
    ld (ended),a
    ld (said),a
    ei

; ---------------------------------------------------------------- each frame
loop:
    call sync
    ld hl,count
    inc (hl)
    call lamps
    call sleigh
    call scroller
    call snow
    call speech
    call anykey
    jr z,loop

    di
    call silence
    ld hl,(old38)
    ld (#38),hl
    ld a,(old38+2)
    ld (#3A),a
    exx                         ; the firmware's own mode and ROM state
    out (c),c
    exx
    pop iy
    pop ix
    ei
    ret

sync:
    ld hl,frame
    xor a
sync1:
    cp (hl)
    jr z,sync1
    ld (hl),a
    ret

fontcopy:
    ld bc,#7F88                 ; lower ROM on, upper off, mode 0
    out (c),c
    ld hl,#3900                 ; from character 32
    ld de,font
    ld bc,768
    ldir
    ld bc,#7F8C                 ; both off
    out (c),c
    ret
fontend:

;  HL: 17 hardware colours, the border first
setinks:
    ld bc,#7F10
    out (c),c
    ld a,(hl)
    inc hl
    out (c),a
    ld c,0
ink1:
    out (c),c
    ld a,(hl)
    inc hl
    out (c),a
    inc c
    bit 4,c
    jr z,ink1
    ret

; ------------------------------------------------------- the lamps, the stars
lamps:
    ld a,(beat)
    and 3
    ld e,a
    ld d,0
    ld hl,lampcol               ; four colours, then the first three again
    add hl,de
    ld bc,#7F0A
lamp1:
    out (c),c
    ld a,(hl)
    inc hl
    out (c),a
    inc c
    ld a,c
    cp 14
    jr nz,lamp1
    ld a,(count)                ; two sorts of star, each at its own pace
    rrca
    rrca
    and 15
    ld e,a
    ld hl,twinkle1
    add hl,de
    out (c),c
    ld a,(hl)
    out (c),a
    inc c
    ld a,(count)
    rrca
    rrca
    rrca
    and 15
    ld e,a
    ld hl,twinkle2
    add hl,de
    out (c),c
    ld a,(hl)
    out (c),a
    ret

; ------------------------------------------------------------------ the sleigh
;  (sx) is the byte column it starts in, -SW..80; 100 when it is away.
;  The upper seven lines are done in even frames, the lower six in odd ones.
sleigh:
    ld a,(sx)
    cp 100
    jr nz,flying
    ld a,(beat)
    cp FLY1
    jr z,takeoff
    cp FLY2
    ret nz
takeoff:
    ld a,(count)                ; start with an even frame
    rra
    ret c
    ld a,-SW
    ld (sx),a
flying:
    ld a,(count)
    rra
    ld a,0
    ld b,7
    jr nc,upper
    ld a,7
    ld b,6
upper:
    ld (srow),a
    ld c,a
    ld a,b
    ld (srows),a
    ;  which columns of it are on the screen
    ld a,(sx)
    ld d,0                      ; D: columns to leave out at its left
    or a
    jp p,noleft
    neg
    ld d,a
    xor a
noleft:
    ld (scol),a
    ld e,a
    ld a,80                     ; E: how many are left at its right
    sub e
    ld e,a
    ld a,SW
    sub d
    cp e
    jr c,width
    ld a,e
width:
    ld (swid),a
    or a
    jr z,moved
    ld a,d
    ld (sskip),a
    ;  the sprite: step of the gallop, line, column
    ld hl,sleigh0
    ld a,(count)
    and 16
    jr z,step0
    ld hl,sleigh1
step0:
    ld a,c
    or a
    jr z,rowok
    ld de,SW*7
    add hl,de
rowok:
    ld a,(sskip)
    ld e,a
    ld d,0
    add hl,de
    ex de,hl                    ; DE: the sprite
srow1:
    ld a,(srow)
    add a,LANE
    ld l,a
    ld h,linelo/256
    ld a,(scol)
    add a,(hl)
    inc h
    ld h,(hl)
    ld l,a
    jr nc,srow2
    inc h
srow2:
    ld a,(swid)
    ld b,a
sbyte:
    ld a,(de)
    inc de
    res 7,h
    or a
    jr nz,solid
    ld a,(hl)
    set 7,h
    ld (hl),a
    inc hl
    djnz sbyte
    jr sbytex
solid:
    push de
    ld e,a
    ld d,masks/256
    ld a,(de)                   ; the pixels that stay
    and (hl)
    or e
    pop de
    set 7,h
    ld (hl),a
    inc hl
    djnz sbyte
sbytex:
    ld a,(swid)                 ; the sprite's next line
    neg
    add a,SW
    add a,e
    ld e,a
    jr nc,srow3
    inc d
srow3:
    ld hl,srow
    inc (hl)
    ld hl,srows
    dec (hl)
    jr nz,srow1
moved:
    ld a,(count)
    rra
    ret nc                      ; the lower half still has to follow
    ld hl,sx
    inc (hl)
    ld a,(hl)
    cp 80
    ret nz
    ld (hl),100
    ret

; ---------------------------------------------------------------- the scroller
;  One byte, two pixels, a frame. The letters are the CPC's, twice as high.
scroller:
    ld a,(column)
    inc a
    and 3
    ld (column),a
    jr nz,samech
    ld hl,(textptr)
    inc hl
    ld a,(hl)
    or a
    jr nz,nowrap
    ld hl,text
    ld a,(hl)
nowrap:
    ld (textptr),hl
    sub 32
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,font
    add hl,de
    ld de,glyph
    ld bc,8
    ldir
samech:
    ld hl,glyph
    ld ix,bandlines
    ld b,8
sline:
    push bc
    xor a                       ; the two leftmost dots of this row
    rl (hl)
    rla
    rl (hl)
    rla
    inc hl
    push hl
    ld e,a
    ld d,0
    ld hl,dots
    add hl,de
    ld a,(hl)
    call shift
    call shift
    pop hl
    pop bc
    djnz sline
    ret
shift:                          ; the line at (IX) one byte to the left, A at its end
    ld e,(ix+0)
    ld d,(ix+1)
    inc ix
    inc ix
    ld h,d
    ld l,e
    inc hl
    repeat 79
    ldi
    rend
    ld (de),a
    ret

; ---------------------------------------------------------------- the snow
;  A flake is 8 bytes: where it was drawn (2), y (fraction, line), x, sway, -, -
seed:
    ld hl,flakes
    ld b,FAR+MID+NEAR
seed1:
    ld (hl),0                   ; "drawn" at the picture's first byte
    inc l
    ld (hl),#C0
    inc l
    call random
    ld (hl),a
    inc l
seed2:
    call random
    cp FLOOR
    jr nc,seed2
    ld (hl),a
    inc l
    call randomx
    ld (hl),a
    inc l
    call random
    ld (hl),a
    inc l
    inc l
    inc hl
    djnz seed1
    ret

randomx:                        ; 6..149
    call random
    cp 144
    jr nc,randomx
    add a,6
    ret
random:
    push hl
    ld hl,(rnd)
    ld a,h
    rra
    ld a,l
    rra
    xor h
    ld h,a
    ld a,l
    rra
    ld a,h
    rra
    xor l
    ld l,a
    xor h
    ld h,a
    ld (rnd),hl
    ld a,l
    pop hl
    ret

;  move: HL at a flake's y fraction, speed; out: C the line, HL at x
    macro FALL lo,hi
    ld a,(hl)
    add a,{lo}
    ld (hl),a
    inc l
    ld a,(hl)
    adc a,{hi}
    cp FLOOR
    call nc,newflake
    ld (hl),a
    ld c,a
    inc l
    mend

;  where: C the line, HL at x -> DE the address, A the column in pixels, carry: the right one
    macro WHERE
    ld b,linelo/256
    ld a,(bc)
    ld e,a
    inc b
    ld a,(bc)
    ld d,a
    inc l
    ld a,c
    add a,(hl)
    ld c,a
    ld b,sway/256
    ld a,(bc)
    dec l
    add a,(hl)
    srl a
    mend

    macro WIPE                  ; DE an old address: the clean picture's byte back
    res 7,d
    ld a,(de)
    set 7,d
    ld (de),a
    mend

    macro DOWN                  ; DE one line down
    ld a,d
    add a,8
    ld d,a
    jr nc,@ok
    ld a,e
    add a,#50
    ld e,a
    ld a,d
    adc a,#C0
    ld d,a
@ok
    mend

    macro DOT pen               ; the pixel at DE that C has the mask of
    ld a,(de)
    and c
    ld b,a
    ld a,c
    cpl
    and {pen}
    or b
    ld (de),a
    mend

newflake:                       ; at the top again, somewhere else
    inc l
    call randomx
    ld (hl),a
    dec l
    xor a
    ret

    align 256,0
masks:
    include 'masks.inc'
linelo:
    include 'lines.inc'
sway:
    include 'sway.inc'
flakes:
    ds (FAR+MID+NEAR)*8,0

snow:
    ld hl,flakes
    ld a,(count)
    rra
    jr c,far0
    ld hl,flakes+FAR*4
far0:
    ld b,FAR/2
far1:
    push bc
    ld e,(hl)
    inc l
    ld d,(hl)
    WIPE
    inc l
    FALL 0,1                    ; every other frame: half a line a frame
    WHERE
    push af
    add a,e
    ld e,a
    jr nc,far2
    inc d
far2:
    pop af
    ld c,#55
    jr nc,far3
    ld c,#AA
far3:
    DOT PALEBYTE
    ld a,l
    and #F8
    ld l,a
    ld (hl),e
    inc l
    ld (hl),d
    ld a,l
    add a,7
    ld l,a
    jr nc,far4
    inc h
far4:
    pop bc
    dec b
    jp nz,far1

    ld hl,flakes+FAR*8
    ld b,MID
mid1:
    push bc
    ld e,(hl)
    inc l
    ld d,(hl)
    WIPE
    DOWN
    WIPE
    inc l
    FALL #E0,0
    WHERE
    push af
    add a,e
    ld e,a
    jr nc,mid2
    inc d
mid2:
    pop af
    ld c,#55
    jr nc,mid3
    ld c,#AA
mid3:
    ld a,l
    and #F8
    ld l,a
    ld (hl),e
    inc l
    ld (hl),d
    DOT WHITEBYTE
    DOWN
    DOT WHITEBYTE
    ld a,l
    add a,7
    ld l,a
    jr nc,mid4
    inc h
mid4:
    pop bc
    dec b
    jp nz,mid1

    ld hl,flakes+(FAR+MID)*8
    ld b,NEAR
near1:
    push bc
    ld e,(hl)
    inc l
    ld d,(hl)
    WIPE
    DOWN
    WIPE
    DOWN
    WIPE
    DOWN
    WIPE
    inc l
    FALL #90,1
    WHERE
    add a,e
    ld e,a
    jr nc,near2
    inc d
near2:
    ld a,l
    and #F8
    ld l,a
    ld (hl),e
    inc l
    ld (hl),d
    ld c,#55                    ; round corners would be a pixel each: the first
    DOT WHITEBYTE               ; and the last line have one pixel only
    DOWN
    ld a,WHITEBYTE
    ld (de),a
    DOWN
    ld a,WHITEBYTE
    ld (de),a
    DOWN
    ld c,#AA
    DOT WHITEBYTE
    ld a,l
    add a,7
    ld l,a
    jr nc,near4
    inc h
near4:
    pop bc
    dec b
    jp nz,near1
    ret

; --------------------------------------------------------------- what is said
;  'script' has a half-beat and a text for each; a character goes out a frame.
speech:
    ld hl,(sayptr)
    ld a,h
    or l
    jr z,nextline
    ld a,(hl)
    inc hl
    ld bc,#FBEE
    out (c),a
    cp 13
    jr nz,saymore
    ld hl,0
saymore:
    ld (sayptr),hl
    ret
nextline:
    ld a,(said)
    ld l,a
    ld h,0
    ld d,h
    ld e,l
    add hl,hl
    add hl,de                   ; three bytes each
    ld de,script
    add hl,de
    ld b,(hl)
    ld a,(beat)
    cp b
    ret c
    inc hl
    ld e,(hl)
    inc hl
    ld d,(hl)
    ld (sayptr),de
    ld hl,said
    inc (hl)
    ret

; ------------------------------------------------------------------- the keys
anykey:                         ; not zero: some key is down
    ld bc,#F40E
    out (c),c
    ld bc,#F6C0
    out (c),c
    ld bc,#F600
    out (c),c
    ld bc,#F792
    out (c),c
    ld de,#40FF                 ; D: row 0, E: all of them together
keyrow:
    ld b,#F6
    out (c),d
    ld b,#F4
    in a,(c)
    and e
    ld e,a
    inc d
    ld a,d
    cp #4A
    jr nz,keyrow
    ld bc,#F782
    out (c),c
    ld bc,#F600
    out (c),c
    inc e
    ret

; ------------------------------------------------------------------ variables
old38:   ds 3
frame:   db 0
mwait:   dw 0
mptr:    dw song+1
ended:   db 0
lticks:  db 90
beat:    db 0
said:    db 0
count:   db 0
sx:      db 100
srow:    db 0
srows:   db 0
scol:    db 0
swid:    db 0
sskip:   db 0
column:  db 3
textptr: dw text-1
sayptr:  dw 0
rnd:     dw #2612
glyph:   ds 8,0
font:    ds 768,0

    include 'xmas.inc'
progend:
    assert progend <= #4000
    org #4000
    incbin 'picture.bin'
