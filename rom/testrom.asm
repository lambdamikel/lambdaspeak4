;; A deliberately tiny CPC expansion ROM, for testing |ROMUP.  GPL-3.
;;
;; |ROMUP's whole claim is that a CPC can reflash this card's expansion ROM
;; slots from BASIC, with no programmer and no PROM. Proving that needs a
;; second ROM to upload, and it has to be one we own -- the DK'tronics speech
;; ROM and the game ROMs are not ours to put on a disc, which is what
;; .gitignore's "*.ROM" rule is about.
;;
;; So this is the smallest thing that can answer "did it work?" in two
;; independent ways:
;;
;;   * its init prints a banner, so the CPC's ROM walk finding it after a
;;     reset is visible without typing anything, and
;;   * it adds one RSX, |UPTEST, so the jump block and the name table can be
;;     shown to have survived the trip through &FBEE and the card's flash.
;;
;;     rasm testrom.asm        -> ../roms/TEST.ROM
;;
;; ROMUP.BAS on the demo disc loads it and sends it.

TXT_OUTPUT      equ #BB5A

    org #C000

    db 1                        ; background ROM
    db 0                        ; mark
    db 1                        ; version
    db 0                        ; modification
    dw names

    jp init                     ; entry 0: the ROM walk calls this
    jp r_uptest

;; Name 0 is the ROM's own, and it has a space in it so that nobody can type
;; it as a command -- the same convention LSAI.ROM uses.
names:
    db "UPLOAD TES","T"+#80
    db "UPTES","T"+#80
    db 0

init:
    push de                     ; the firmware's top of free memory; untouched,
    push hl                     ; because this ROM reserves no RAM
    ld hl,banner
    call puts
    pop hl
    pop de
    scf                         ; carry set: initialised
    ret

r_uptest:
    ld hl,msg
    jp puts

puts:
    ld a,(hl)
    or a
    ret z
    inc hl
    push hl
    call TXT_OUTPUT
    pop hl
    jr puts

;; Every line within 39 columns: the banner prints during the ROM walk, which
;; is always MODE 1, and the first version wrapped there.
banner:
    db "UPLOAD TEST ROM 1.0 -- in one piece.",13,10,0
msg:
    db "|UPTEST works, so |ROMUP wrote this ROM",13,10
    db "and the card is serving it. Its jump",13,10
    db "block and name table survived the trip",13,10
    db "out through &FBEE and into flash.",13,10,0

    assert $-#C000 <= #4000

    defs #4000-($-#C000),#FF    ; a ROM is 16 KB whether it needs to be

    save "../roms/TEST.ROM",#C000,#4000
