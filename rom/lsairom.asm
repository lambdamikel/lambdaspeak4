;; LambdaSpeak AI -- the card's own CPC expansion ROM.  GPL-3.
;;
;; A background ROM of RSX commands for everything this card actually does,
;; and nothing it does not. That is the whole design brief, and it comes from
;; an evening spent watching TFM's LS3.ROM drive this card: most of it works,
;; but of its 79 commands eleven sent bytes we had no case for and four sent
;; bytes we implemented as something else -- `&E9` was `|CONFON` there and
;; GETSPO here, which put this card into text-collection mode and ate every
;; command after it. docs/ls3-rom-commands.md has the table. Since 2026-11-05
;; the card gives LambdaSpeak 3 those bytes back, and what it adds goes
;; through &D0 (extx, below).
;;
;; So this ROM speaks the current protocol:
;;
;;   * the five-step getter handshake with the 255 sentinel, read in Z80 where
;;     it belongs. BASIC never polls, which is what RTC.BAS had to do, badly,
;;     for two days.
;;   * `&E4` once at init, so a card left in `&C7` by other software is put
;;     back into the five-step protocol. One line, and it would have saved an
;;     evening.
;;   * `&C7` is never used. One read per value cannot starve, but the card
;;     fills the FIFO with copies and the leftovers are read by the NEXT
;;     getter, so values stop advancing. That is what made the clock read
;;     temperature:hours:minutes.
;;   * the getter DELAY commands (`&E4`/`&E0`/`&E5` slow/fast) are not
;;     exposed, because `get_delay_ms` in the firmware is written and never
;;     read. Reads drive the sequence; there is nothing to wait for.
;;
;; Not here, deliberately: `|EPSON` (`&EF` reaches the card's Epson parser,
;; which handles only `:-)n`), and LS3's `|CONFON`/`|CONFOFF`/`|BLOCKON`/
;; `|BLOCKOFF`/`|SPEAKMODE`: LS3.ROM covers them, and since 2026-11-05
;; their bytes mean on this card what they meant on LambdaSpeak 3.
;;
;;     rasm lsairom.asm        -> ../roms/LSAI.ROM
;;
;; which is where tools/romloader.py already looks for it: the `lsai` entry
;; in its pulldown lights up as soon as this file exists.

SSA1            equ #FBEE       ; the SSA-1's port, and this card's
TXT_OUTPUT      equ #BB5A       ; one character, in A
TXT_SET_CURSOR  equ #BB75       ; H = column, L = row
TXT_CLEAR_WINDOW equ #BB6C
SCR_SET_MODE    equ #BC0E
KM_READ_CHAR    equ #BB09       ; carry set and A = the key, if one is waiting
KM_TEST_KEY     equ #BB1E       ; A = the key NUMBER; Zero false if it is down
TXT_GET_CURSOR  equ #BB78       ; H = column, L = row, both 1-based; A = roll count
TXT_GET_WINDOW  equ #BB69       ; L = top row, E = bottom row, 0-based
TXT_RD_CHAR     equ #BB60       ; A = the character at the cursor, carry set
SCR_GET_MODE    equ #BC11       ; A = 0, 1 or 2
KM_WAIT_CHAR    equ #BB06       ; blocks in the CPC's own ROM until a key
MC_WAIT_FLYBACK equ #BD19       ; returns at the start of the next frame flyback
CLKROW          equ 7           ; the top row of the big digits
;; Eight glyphs, seven wide, eight apart: the first at CLKCOL and the last
;; ending at CLKCOL+62, so 63 columns of it. Centred in MODE 2's eighty puts
;; the first at (80-63)/2+1 = 9. It was 12, which left it sitting to the right.
CLKCOL          equ 7
;; 7, not the 9 that arithmetic alone suggests. The digits are not
;; symmetrical in their cells: "1" is `     12`, ink only in the right two
;; columns, and "2" starts two in -- so with 21:xx on screen the visible left
;; edge sits further right than the glyph does, and it reads as off-centre.
;; Shifted two columns left to make it look right rather than measure right.

;; ---------------------------------------------------------------- header
;; Type 1 is a background ROM. The jump block and the name table are
;; PARALLEL lists, and entry 0 is NOT a command: it is the initialisation the
;; firmware's ROM walk calls once per reset, and name 0 is the ROM's own name.
;; Getting that wrong is what made the vector head ROM start itself at every
;; boot. The name has a space in it so it cannot be typed as a command.

    org #C000

    db 1                        ; background ROM
    db 0                        ; mark
    db 1                        ; version
    db 0                        ; modification
    dw names

    jp init                     ; entry 0: the ROM walk calls this

;; ------------------------------------------------------------ jump block
;; One entry per name, in the same order.

    jp r_say
    jp r_spo
    jp r_phon
    jp r_flush
    jp r_stop
    jp r_spscreen

    jp r_dectalk
    jp r_ssa1
    jp r_dktronics
    jp r_emussa1
    jp r_emudk

    jp r_volume
    jp r_voice
    jp r_rate
    jp r_flushdelay
    jp r_version
    jp r_mode

    jp r_saytime
    jp r_saydate
    jp r_saytemp
    jp r_time
    jp r_date
    jp r_temp
    jp r_settime
    jp r_setdate

    jp r_mp3
    jp r_mp3stop
    jp r_mp3pause
    jp r_mp3next
    jp r_mp3prev
    jp r_mp3vol
    jp r_serial

    jp r_midi
    jp r_midiser
    jp r_midioff
    jp r_midipiano
    jp r_midinote
    jp r_midiprog
    jp r_midicc
    jp r_midipanic
    jp r_playcity
    jp r_pcinfo
    jp r_pcclock
    jp r_pcreg
    jp r_pcnote
    jp r_pcoff

    jp r_hit
    jp r_drum
    jp r_drumhz
    jp r_drumold
    jp r_amdrum

    jp r_pcmup
    jp r_pcmplay
    jp r_pcmget
    jp r_pcmerase
    jp r_pcmtest
    jp r_pcmdef
    jp r_piano

    jp r_romup
    jp r_romnum
    jp r_loadfd
    jp r_savefd
    jp r_flashdisc
    jp r_flashdiscs
    jp r_erasefd
    jp r_vortex
    jp r_ddi1
    jp r_dskcopy

    jp r_reset
    jp r_led
    jp r_busled
    jp r_echo
    jp r_bigclock
    jp r_lsinfo
    jp r_help
    jp r_help                   ; |LSHELP, the same routine

;; ------------------------------------------------------------ name table
;; Bit 7 marks the last character of each name; a zero ends the table.

names:
    db "LAMBDASPEAK A","I"+#80   ; name 0: the ROM, not a command

    db "SA","Y"+#80
    db "SP","O"+#80
    db "PHO","N"+#80
    db "FLUS","H"+#80
    db "STO","P"+#80
    db "SPSCREE","N"+#80

    db "DECTAL","K"+#80
    db "SSA","1"+#80
    db "D","K"+#80
    db "EMUSSA","1"+#80
    db "EMUD","K"+#80

    db "VOLUM","E"+#80
    db "VOIC","E"+#80
    db "RAT","E"+#80
    db "FLUSHDELA","Y"+#80
    db "VERSIO","N"+#80
    db "MOD","E"+#80

    db "SAYTIM","E"+#80
    db "SAYDAT","E"+#80
    db "SAYTEM","P"+#80
    db "TIM","E"+#80
    db "DAT","E"+#80
    db "TEM","P"+#80
    db "SETTIM","E"+#80
    db "SETDAT","E"+#80

    db "MP","3"+#80
    db "MP3STO","P"+#80
    db "MP3PAUS","E"+#80
    db "MP3NEX","T"+#80
    db "MP3PRE","V"+#80
    db "MP3VO","L"+#80
    db "SERIA","L"+#80

    db "MID","I"+#80
    db "MIDISE","R"+#80
    db "MIDIOF","F"+#80
    db "MIDIPIAN","O"+#80
    db "MIDINOT","E"+#80
    db "MIDIPRO","G"+#80
    db "MIDIC","C"+#80
    db "MIDIPANI","C"+#80
    db "PLAYCIT","Y"+#80
    db "PCINF","O"+#80
    db "PCCLOC","K"+#80
    db "PCRE","G"+#80
    db "PCNOT","E"+#80
    db "PCOF","F"+#80

    db "HI","T"+#80
    db "DRU","M"+#80
    db "DRUMH","Z"+#80
    db "DRUMOL","D"+#80
    db "AMDRU","M"+#80

    db "PCMU","P"+#80
    db "PCMPLA","Y"+#80
    db "PCMGE","T"+#80
    db "PCMERAS","E"+#80
    db "PCMTES","T"+#80
    db "PCMDE","F"+#80
    db "PIAN","O"+#80

    db "ROMU","P"+#80
    db "ROMNU","M"+#80
    db "LOADFLASHDIS","C"+#80
    db "SAVEFLASHDIS","C"+#80
    db "FLASHDIS","C"+#80
    db "FLASHDISC","S"+#80
    db "ERASEFLASHDIS","C"+#80
    db "VORTE","X"+#80
    db "DDI","1"+#80
    db "DSKCOP","Y"+#80

    db "RESE","T"+#80
    db "LE","D"+#80
    db "BUSLE","D"+#80
    ;;  LSECHO, not ECHO: the SSA-1 software's loader tests for its own |ECHO
    ;;  with ON ERROR -- "SSA1 Software already installed" -- and found ours.
    db "LSECH","O"+#80
    db "BIGCLOC","K"+#80
    db "LSINF","O"+#80
    db "LSAIHEL","P"+#80
    db "LSHEL","P"+#80          ; LS3 called it this; both work
    db 0

;; ------------------------------------------------------------------- init
;; Called once per reset, for every ROM in turn. It announces itself, because
;; a ROM that says nothing leaves no sign it loaded -- and it puts the card
;; into the five-step getter protocol, in case other software left it in &C7.
;;
;; Carry set means initialised. DE carries the firmware's top of free memory
;; and is left alone, because a ROM lowers it only to reserve RAM and this one
;; reserves none. HL and DE are pushed around TXT OUTPUT, which promises
;; nothing about either.

init:
    push de
    push hl
    ld hl,banner
    call puts
    ld bc,SSA1                  ; and make sure the getters are the long form
    ld a,#E4
    out (c),a
    pop hl
    pop de
    scf
    ret

banner:
    db "LambdaSpeak AI ROM 1.0",13,10
    db "|LSAIHELP lists the commands.",13,10,0

;; ---------------------------------------------------------------- helpers

;; HL = a zero-terminated string.
puts:
    ld a,(hl)
    or a
    ret z
    inc hl
    push hl
    call TXT_OUTPUT
    pop hl
    jr puts

;; A pause between writes, and nothing else.
;;
;; |SAY spoke on every SECOND call and reset the card in between. The ROM
;; writes a mode byte, five characters and a carriage return in about thirty
;; microseconds out of `out (c),e` in a loop, where DECTALK.BAS -- which has
;; always worked -- dribbles the same bytes out of BASIC. Speed was the only
;; difference any test could find: the card's DECtalk path is fine when driven
;; over USB, the bytes on the bus are correct in MAME, and a host replay of the
;; sequence is clean under ASan. Mike's suggestion was to slow the writes down.
;;
;; The first attempt polled the card's READY bit instead. That was worse -- it
;; crashed hard rather than every other time -- and obvious afterwards: in the
;; DECtalk mode READY means "finished speaking", so it never came ready inside
;; the loop's patience and simply read &FBEE two thousand times per byte.
;; Thousands of read events into the one part of this card where every fault
;; today has lived. A pause touches the bus not at all.
;;
;; About 0.8 ms a byte at 4 MHz, which is roughly BASIC's own pace. A
;; forty-character line costs 32 ms, which nobody will notice and the card
;; evidently needs.
;;
;; This is a WORKAROUND. A burst of writes thirty microseconds apart must not
;; be able to reset the card, and that it does is a firmware bug -- in the
;; write ISR, the PIO, or their dealings with core 1 -- which this only stops
;; provoking.
pace:
    push bc
    ld b,0                      ; 256 turns of djnz
pace_loop:
    djnz pace_loop
    pop bc
    ret

;; Wait until the card has finished speaking -- and do the waiting INSIDE THE
;; CPC'S OWN FIRMWARE, which is the point.
;;
;; |SAY spoke on the first call and reset the CPC on the second. The card does
;; not reset: its uptime runs on through. What dies is the CPC, because it is
;; executing this ROM out of the card's emulated upper ROM while the card is
;; busy speaking -- core 1 on DECtalk, thrashing the flash cache -- and one
;; mis-served instruction fetch is enough to send the Z80 into nonsense. That
;; is the screen garbage. It explains why DECTALK.BAS has always worked: BASIC
;; runs from RAM and fetches nothing from the card while it speaks.
;;
;; A delay loop in this ROM is no good, because the loop itself is fetched from
;; the card -- Mike's own objection to the idea. The way out is his too: spend
;; the wait in the CPC's LOWER ROM, which is real silicon. MC WAIT FLYBACK
;; returns at the next frame flyback, so twenty milliseconds pass with nothing
;; fetched from the card at all, and the loop costs about five fetches a frame
;; instead of a tight loop's hundreds of thousands.
;;
;; Reading &FBEE is I/O, not a ROM read, so the status poll never troubles the
;; ROM responder either.
;;
;; Bounded at a hundred frames, two seconds, so a card that never goes ready
;; costs a pause and not the machine. 32 is READY in the DECtalk and Epson
;; modes; in the SP0256 modes bit 5 is always set, so this returns at once.
;; One frame of waiting, and nearly all of it spent in the CPC's lower ROM.
;;
;; MC WAIT FLYBACK is NOT a frame. It is "wait until VSYNC is 1" -- six
;; instructions in Machine.asm -- so it returns at once for as long as the
;; flyback lasts, and calls made in a loop collapse into a single frame.
;; |MIDINOTE,1,64,100,25 held its note for THIRTEEN frames rather than
;; twenty-five until this existed, and MAME is what counted them. waitidle
;; below had the same fault and simply timed out sooner than it claimed.
;;
;; So let the flyback end first, polling PPI port B here. That costs the
;; width of the VSYNC pulse and no more; the other nineteen-odd milliseconds
;; go to MC WAIT FLYBACK, where nothing at all is fetched from this card.
waitframe:
    ld bc,#F500                 ; PPI port B; bit 0 is the CRTC's VSYNC
wf_busy:
    in a,(c)
    rra
    jr c,wf_busy                ; still inside the flyback: let it pass
    jp MC_WAIT_FLYBACK          ; and wait for the next one over there

waitidle:
    ld e,100
wi_loop:
    push de
    call waitframe              ; twenty milliseconds in the lower ROM
    ld bc,SSA1
    in a,(c)
    pop de
    and 32
    ret nz
    dec e
    jr nz,wi_loop
    ret

;; A = a control byte. Sends it, once the card will take it.
send:
    ld bc,SSA1
    out (c),a
    jp pace                     ; let the card breathe before the next byte

;; &D0, then A: one of the card's own commands, LS4_X_* in ls4_proto.h. The
;; argument byte is the caller's to send; ext0 sends 0.
;;
;; These had control bytes of their own -- &E8 |SPO, &E9 |PHON, &EA |MIDI,
;; &C3/&C6 PlayCity, &C5 |BUSLED -- until 2026-11-05, when the card gave
;; them back to LambdaSpeak 3, whose programs send them meaning something
;; else. LambdaSpeak 3 never sends &D0.
extx:
    push af
    ld a,#D0 : call send
    pop af
    jp send
ext0:
    call extx
    xor a
    jp send

;; Complain and abandon the command. The RSX's own return address is dropped,
;; so the caller returns to BASIC rather than running on with bad parameters.
badargs:
    pop af
    ld hl,msg_args
    call puts
    ret

msg_args:
    db "Bad parameter count.",13,10,0

;; Require exactly N parameters, where N is in C. Returns only if A == C.
needc:
    cp c
    ret z
    jr badargs

;; A getter, the five-step way. A = the command byte in, value out.
;;
;; The card answers 0 while it works, then the value, then 255, then one more
;; 0. So poll, keep the previous byte, and stop at the sentinel: the byte
;; before it is the answer. Self-synchronising -- it does not matter how many
;; zeros come first, how fast we read, or where we came in -- which is why it
;; survives leftovers where the &C7 handshake does not.
;;
;; The trailing zero is read as well, which finishes the sequence and leaves
;; the card showing READY. Bounded, so a card that is not there costs a
;; moment rather than the machine.
getter:
    ld bc,SSA1
    out (c),a
    ;;  Which marker is safe depends on the mode, and getting this wrong is
    ;;  what made |VERSION,@v% answer 0 from the power-up mode.
    ;;
    ;;  The reply is 0, the value, 255, 0 -- but reads before it is ready
    ;;  return the STATUS, and in the SP0256 modes a status byte can be &FF.
    ;;  Polling for 255 therefore matched the status on the very first read,
    ;;  the loop stopped at once, and the "byte before the sentinel" was
    ;;  still nothing. In the DECtalk mode the status is 32, so the same code
    ;;  worked there -- which is why this looked fine until it was tried from
    ;;  a freshly reset card.
    ;;
    ;;  So read the status once and choose:
    ;;    0 or 32       -- DECtalk, Epson or LambdaDrum: READY is 32, BUSY 0.
    ;;                     255 cannot be one, so the sentinel is reliable.
    ;;    anything else -- an SP0256 mode, 3F/7F/BF/FF. 0 cannot be one, so
    ;;                     the reply's LEADING zero is reliable instead.
    ;;  If the reply happens to be ready already, this first read takes its
    ;;  leading zero and the first branch handles it correctly anyway.
    ;;
    ;;  32 used to take the second branch, which waits for a 0 -- and in
    ;;  those modes 0 IS a status. A card idle at the first read and talking
    ;;  by the second answered BUSY, the wait took that for the reply's
    ;;  leading zero, and the byte after it came back as the value: |BIGCLOCK
    ;;  drew a wrong hour now and then, which is when SPACE had just set
    ;;  DECtalk talking. MAME's stand-in card made |TIME print 00:41:07 for
    ;;  23:41:07 the same way.
    in a,(c)
    or a
    jr z,get_sentinel
    cp 32
    jr z,get_sentinel

    ;; An SP0256 mode: wait for the leading zero, then take the next byte.
    ld hl,2000
get_w0:
    in a,(c)
    or a
    jr z,get_value
    dec hl
    ld a,h
    or l
    jr nz,get_w0
    ld a,255                    ; it never started; say so rather than lie
    ret
get_value:
    in a,(c)                    ; the value
    ld d,a
    in a,(c)                    ; the 255
    in a,(c)                    ; and the trailing zero
    ld a,d
    ret

    ;; An emulation mode: poll for the sentinel, keeping the byte before it.
get_sentinel:
    ld d,0
    ld hl,2000
get_poll:
    in a,(c)
    cp 255
    jr z,get_done
    ld d,a
    dec hl
    ld a,h
    or l
    jr nz,get_poll
    ld a,255
    ret
get_done:
    in a,(c)                    ; the trailing zero
    ld a,d
    ret

;; Write A into the integer variable whose address is the parameter at IX+L.
;; BASIC integers are two bytes, little-endian, and @var% passes the address.
storea:
    ld h,0
    ld l,a
    jr store_hl

;; HL = the value, IY = the variable's address.
store_hl:
    ld (iy+0),l
    ld (iy+1),h
    ret

;; Send the string whose DESCRIPTOR address is at IX+0/IX+1 -- or, from
;; sendstr_hl, in HL. A descriptor is three bytes: the length, then the
;; address of the text.
sendstr:
    ld l,(ix+0)
    ld h,(ix+1)
sendstr_hl:
    ld a,(hl)                   ; length
    or a
    ret z
    inc hl
    ld e,(hl)
    inc hl
    ld d,(hl)
    ex de,hl                    ; HL = the text
str_loop:
    ld bc,SSA1
    ld e,(hl)
    out (c),e
    inc hl
    push af
    push hl
    call pace
    pop hl
    pop af
    dec a
    jr nz,str_loop
    ret

;; ------------------------------------------------------------------ speech

;; |SAY,"text"  -- text in the current mode, terminated so it is spoken now.
r_say:
    ld c,1
    call needc
    call sendstr
    ;; The carriage return is written LAST, and the very next instruction is
    ;; the RET -- deliberately, and this is the whole point of the routine.
    ;;
    ;; ls4_proto_write runs in the card's write ISR, and the CR is the byte
    ;; that makes it do the work: build the DECtalk line and hand it to core 1.
    ;; That is a long ISR, and whatever the Z80 fetches immediately afterwards
    ;; comes from this ROM, which the card must serve while it is in there. One
    ;; mis-served fetch and the CPC is executing nonsense.
    ;;
    ;; So there is exactly one fetch of ours in that window -- the RET -- and
    ;; then execution is back in BASIC, in RAM, where the card cannot hurt it.
    ;; Four things were tried before this and all of them widened the window
    ;; rather than closing it: pacing the writes, polling READY, waiting on
    ;; frame flyback, and a |SAYK that blocked in the CPC's own firmware on a
    ;; keypress so that NOTHING was fetched from the card during the speech.
    ;; That last one still crashed, which is what finally pointed at the moment
    ;; of the CR rather than the duration of the speech. It was a diagnostic
    ;; and never a command anyone would want -- it waits for a key -- so it is
    ;; gone now that |SAY works; this note is what it was for.
    ld bc,SSA1
    ld a,13
    out (c),a
    ret

;; |SPO,"text"  -- &D0 &40 0: the card's own letter-to-sound, through the SP0256.
r_spo:
    ld c,1
    call needc
    ld a,#40
    call ext0
    call sendstr
    ld a,13
    call send
    jp waitidle

;; |PHON,"text"[,@b$] -- &D0 &41 0: the card's letter-to-sound, handed back
;; rather than spoken. The reply is &AA, a count, then the allophones, each
;; read advancing it by one; until it is ready a read returns the status,
;; which is never &AA (docs/read-triggered-handshake.md).
;;
;; With @b$, for a program: the allophones go into b$, one character each,
;; and LEN(b$) becomes the count -- ASC(MID$(b$,i,1)) is the i-th. b$ must
;; already be long enough and live in string space, b$=SPACE$(100), never a
;; literal in the program text, which this would overwrite. Without it, for a
;; person: they are printed.
;;
;; It used to say "Allophones are waiting. Read them with INP(&FBEE)" and
;; leave the reading to BASIC. In a DK'tronics mode, where the card is silent
;; at &FBEE, INP() then read the floating bus -- 120, the &78 of the
;; IN A,(C) that asked -- and Mike read 120 and wondered what mode it
;; wanted. So the ROM does the reading, and a card that never answers is
;; reported in the flash disc commands' words, which name both ways out. A
;; program can still do the exchange with OUT and INP itself.
r_phon:
    cp 2
    jr z,ph_into
    ld c,1
    call needc
    ld l,(ix+0)
    ld h,(ix+1)
    call ph_ask
    ret nc
    push af
    call putdec                 ; HL, DE and C go; TXT_OUTPUT keeps the rest
    ld hl,msg_phon
    call puts
    pop af
    or a
    jp z,crlf
    ld b,a
ph_read:
    push bc
    ld bc,SSA1
    in a,(c)
    call putdec
    ld a,' '
    call TXT_OUTPUT
    pop bc
    djnz ph_read
    jp crlf

;; |PHON,@a$,@b$ -- parameters arrive last first, so the text is at IX+2.
;; A card that does not answer leaves b$ empty, so LEN(b$)=0 says so to a
;; program as well as the message does to a person.
ph_into:
    ld l,(ix+2)
    ld h,(ix+3)
    call ph_ask
    jr c,ph_answered
    ld l,(ix+0)
    ld h,(ix+1)
    ld (hl),0
    ret
ph_answered:
    ld e,a                      ; E = allophones still to read
    ld l,(ix+0)
    ld h,(ix+1)                 ; b$'s descriptor
    push hl
    ld d,(hl)                   ; D = room left in b$
    push de                     ; the room it started with, and the count
    inc hl
    ld a,(hl)
    inc hl
    ld h,(hl)
    ld l,a                      ; HL = b$'s text
    ld a,e
    or a
    jr z,ph_done
ph_fill:
    ld bc,SSA1
    in a,(c)
    ld b,a
    ld a,d
    or a
    jr z,ph_full                ; no room: read it anyway, to finish the reply
    ld (hl),b
    inc hl
    dec d
ph_full:
    dec e
    jr nz,ph_fill
ph_done:
    pop bc                      ; B = the room it started with, C = the count
    ld a,b
    sub d                       ; how many went in
    pop hl
    ld (hl),a                   ; LEN(b$)
    cp c
    ret z
    ld hl,msg_phon_short
    jp puts

;; HL = the text's descriptor. Asks the card for its allophones and waits for
;; the reply, bounded to about a second: carry set and A = the count -- or
;; carry clear, with the card's silence reported.
ph_ask:
    push hl
    ld a,#41                    ; &D0 &41 0: hand the allophones back
    call ext0
    pop hl
    call sendstr_hl
    ld a,13
    call send
    ld bc,SSA1
    ld de,0
ph_wait:
    in a,(c)
    cp #AA
    jr z,ph_got
    dec de
    ld a,d
    or e
    jr nz,ph_wait
    ld hl,msg_fd_mute
    call puts
    or a                        ; carry clear: nobody answered
    ret
ph_got:
    in a,(c)                    ; the count
    scf
    ret

msg_phon:       db " allophones: ",0
msg_phon_short: db "The string is too short for them all:",13,10
                db "make it with SPACE$ first.",13,10,0

r_flush:
    ld a,#DE
    jp send

r_stop:
    ld a,#DF
    jp send

;; |SPSCREEN[,x1,y1,x2,y2] -- read the text screen aloud.
;;
;; The point is retrofitting speech to a program you are not going to modify:
;; let it print as it always did, then have the card read the part of the
;; screen that matters. No patching of text output routines, no source.
;;
;; With no parameters it reads the whole screen, taking the width from
;; SCR GET MODE -- 20, 40 or 80 columns, always 25 rows. With four it reads
;; that window, 1-based and inclusive, the same coordinates LOCATE uses.
;;
;; Rows are read with TXT RD CHAR, which returns what is actually on the
;; screen rather than what was printed, so it also picks up anything drawn by
;; the firmware or by another ROM. Trailing spaces are trimmed and a row of
;; nothing but spaces ends the utterance rather than being spoken, which gives
;; DECtalk its phrasing for free: a blank line is a pause.
;;
;; Utterances are broken before the card's 200-byte text collector can
;; overflow. They are NOT paced against a busy bit -- that would mean fetching
;; the polling loop from this card while it speaks, which is exactly what the
;; |SAY crash was. The card's line queue is sixteen deep instead, which is
;; more than a full MODE 2 screen needs.
;;
;; A ROM has no writable storage, so the window, the character count and the
;; caller's cursor live in eight bytes carved off the stack. SP is lowered
;; first, so an interrupt pushes below them rather than through them.
r_spscreen:
    push iy
    ld hl,0
    add hl,sp
    ld de,-8
    add hl,de
    ld sp,hl
    push hl
    pop iy                      ; IY = eight bytes of our own
    ;;  +0 x1  +1 y1  +2 x2  +3 y2
    ;;  +4 characters sent since the last carriage return
    ;;  +5 the last non-space column of the row being read
    ;;  +6 +7 the caller's cursor, put back on the way out
    or a
    jr nz,ss_args

    ;; No parameters: all 25 rows, and the width of the current mode.
    ld (iy+0),1
    ld (iy+1),1
    ld (iy+3),25
    call SCR_GET_MODE
    and 3
    ld e,a
    ld d,0
    ld hl,ss_width
    add hl,de
    ld a,(hl)
    ld (iy+2),a
    jr ss_go

ss_args:
    ld c,4
    call needc
    ld a,(ix+6) : ld (iy+0),a   ; x1 -- the FIRST parameter is highest
    ld a,(ix+4) : ld (iy+1),a   ; y1
    ld a,(ix+2) : ld (iy+2),a   ; x2
    ld a,(ix+0) : ld (iy+3),a   ; y2

ss_go:
    push iy                     ; same caution as r_help: the firmware
    call TXT_GET_CURSOR         ; promises nothing about the registers, and
    pop iy                      ; (iy+6) below would write who knows where
    ld (iy+6),h
    ld (iy+7),l
    ld a,#EE : call send        ; DECtalk, or the text is not speech
    ld (iy+4),0
    ld l,(iy+1)                 ; L = the row being read

ss_row:
    ;; Backwards from x2 for the last thing worth saying.
    ld h,(iy+2)
ss_back:
    call rdchar
    cp ' '
    jr nz,ss_have
    ld a,h
    cp (iy+0)
    jr z,ss_blank               ; the whole row is spaces
    dec h
    jr ss_back

ss_have:
    ld (iy+5),h
    ;; Will this row fit in what the card has already collected?
    ld a,(iy+5)
    sub (iy+0)
    inc a                       ; A = how many characters the row is worth
    add a,(iy+4)
    cp 180
    jr c,ss_room
    call ss_flush
ss_room:
    ld h,(iy+0)
ss_fwd:
    call rdchar
    call send
    inc (iy+4)
    ld a,h
    cp (iy+5)
    jr z,ss_eol
    inc h
    jr ss_fwd
ss_eol:
    ld a,' '
    call send                   ; rows run together as words, not as one word
    inc (iy+4)
    jr ss_next

ss_blank:
    ;; An empty row is a sentence break, not something to say.
    ld a,(iy+4)
    or a
    jr z,ss_next
    call ss_flush

ss_next:
    ld a,l
    cp (iy+3)
    jr z,ss_done
    inc l
    jr ss_row

ss_done:
    ld a,(iy+4)
    or a
    jr z,ss_out
    call ss_flush
ss_out:
    ld h,(iy+6)                 ; the caller's cursor, as we found it
    ld l,(iy+7)
    call TXT_SET_CURSOR
    ld hl,8
    add hl,sp
    ld sp,hl
    pop iy
    ret

;; Finish an utterance: the carriage return is what makes the card speak.
ss_flush:
    ld (iy+4),0
    ld a,13
    jp send

;; H = column, L = row. Returns A, and a space for anything unreadable --
;; which is what TXT RD CHAR says about a graphics cell or a user-defined
;; character it cannot name.
rdchar:
    push iy
    push de
    push hl
    call TXT_SET_CURSOR
    call TXT_RD_CHAR
    jr c,rdc_ok
    ld a,' '
rdc_ok:
    pop hl
    pop de
    pop iy
    ret

ss_width:
    db 20, 40, 80, 80           ; MODE 0, 1, 2, and 3 reads as 2 on a CPC

;; ------------------------------------------------------------------- modes

r_dectalk:   ld a,#EE : jp send
r_ssa1:      ld a,#E2 : jp send
r_dktronics: ld a,#E1 : jp send
r_emussa1:   ld a,#ED : jp send
r_emudk:     ld a,#EC : jp send

;; ---------------------------------------------------------------- settings
;; The low nibble carries the value, and 0 means "the default".

;; One integer parameter, 0-15, ORed into the command base in E.
oneval:
    ld c,1
    call needc
    ld a,(ix+0)
    and #0F
    or e
    jp send

r_volume:     ld e,#A0 : jp oneval
r_voice:      ld e,#B0 : jp oneval
r_rate:       ld e,#90 : jp oneval
r_flushdelay: ld e,#80 : jp oneval

;; One getter, E = the command byte.
;;
;; With a parameter it stores into that @var%. With NO parameter it prints the
;; value instead, which is what makes these testable from the keyboard -- and
;; is how most people will want to use them anyway. |VERSION on its own used
;; to answer "Bad parameter count."
onegetter:
    or a                        ; A = how many parameters we were given
    jr z,get_show
    ld c,1
    call needc
    push de
    ld l,(ix+0)
    ld h,(ix+1)
    push hl
    pop iy                      ; IY = the variable
    pop de
    ld a,e
    call getter
    jp storea
get_show:
    ld a,e
    call getter
    call putdec
    jp crlf

;; A = 0..255, printed without leading zeros.
putdec:
    ld h,0
    ld l,a
    ld e,100
    call pd_digit
    ld e,10
    call pd_digit
    ld a,l
    add a,'0'
    jp TXT_OUTPUT
;; L = what is left, E = the place value. Prints the digit if it is not a
;; leading zero.
pd_digit:
    ld d,0
    ld a,l
    ld c,0
pd_sub:
    cp e
    jr c,pd_done
    sub e
    inc c
    jr pd_sub
pd_done:
    ld l,a
    ld a,c
    or a
    jr nz,pd_print
    ld a,h                      ; still leading? then print nothing
    or a
    ret z
    xor a
pd_print:
    ld h,1                      ; a digit has been printed
    add a,'0'
    jp TXT_OUTPUT

r_version: ld e,#C9 : jp onegetter
r_temp:    ld e,#D2 : jp onegetter

;; |MODE -- with @var% it stores the number, with nothing it says which mode
;; the card is in and what the LED bar is showing for it.
;;
;; The bar is five lights, "EPS SPO AM DK SSA1", tabulated the same way on
;; LambdaSpeak 3 so it reads identically on both boards. Worth printing,
;; because the bar is the only thing the card says about itself without being
;; asked, and nothing until now told you how to read it.
r_mode:
    or a
    jr nz,mode_var
    ld a,#CF
    call getter
    ;;  An out-of-range reading means the getter never ran, and saying so is
    ;;  the whole point. This used to `and #0F` and then clamp anything 13 or
    ;;  over to 12, which is Epson -- so a card in MIDI mode, where no getter
    ;;  can run because every byte written goes out of the UART, confidently
    ;;  reported "mode 12: Epson". A wrong answer dressed as a right one.
    cp 13
    jr c,mode_known
    push af
    ld hl,modetext
    call puts
    pop af
    call putdec
    ld hl,mode_huh
    jp puts
mode_known:
    ld e,a
    push de
    ld hl,modetext
    call puts
    pop de
    ld a,e
    push de
    call putdec
    ld hl,modesep
    call puts
    pop de
    ;; HL = the name, which is twelve bytes a row with the LED code behind it
    ld h,0
    ld l,e
    add hl,hl                   ; x2
    add hl,hl                   ; x4
    ld d,h : ld e,l             ; keep x4
    add hl,hl                   ; x8
    add hl,de                   ; x12
    ld de,modenames
    add hl,de
    call puts                   ; the name is zero-terminated inside its row
    ld hl,ledsep
    call puts
    ;; and the five LED bits, which sit at the end of the same row
    jp mode_leds_show
mode_var:
    ld e,#CF
    jp onegetter

;; The row for the mode is 12 bytes: up to 11 characters, a zero, and the LED
;; pattern in the twelfth. Recompute the row rather than keep it in a register
;; across the firmware calls above.
mode_leds_show:
    ld a,#CF
    call getter
    cp 13
    jr c,mls_ok
    ret                         ; unreadable; r_mode has already said so
mls_ok:
    ld h,0
    ld l,a
    add hl,hl
    add hl,hl
    ld d,h : ld e,l
    add hl,hl
    add hl,de
    ld de,modenames + 11
    add hl,de
    ld a,(hl)
    ld b,5                      ; five lights, high bit first
    ld c,a
mls_bit:
    ld a,c
    and #10
    jr z,mls_zero
    ld a,'1'
    jr mls_put
mls_zero:
    ld a,'0'
mls_put:
    push bc
    call TXT_OUTPUT
    pop bc
    sla c
    dec b
    jr nz,mls_bit
    ld hl,ledtail
    jp puts

modetext:  db "mode ",0
modesep:   db ": ",0
;; Two lines, because MODE 1 is forty columns and
;;     mode 11: DECtalk   LED bar 10000  (EPS SPO AM DK SSA1)
;; is fifty-four. The first line is at most 31 -- "mode " plus two digits,
;; the longest name at eleven, and " LED " plus five bits.
ledsep:    db "  LED ",0
ledtail:   db 13,10,"(EPS SPO AM DK SSA1)",13,10,0
mode_huh:  db ": cannot be read in this mode.",13,10
           db "The card is eating every byte.",13,10
           db "|MIDIOFF, or read the LED bar.",13,10,0

;; Twelve bytes a row: the name, a zero, and the bar pattern. The order is the
;; order &CF reports, which is the order of the firmware's own mode enum.
modenames:
    db "SSA-1 SP0",0,0,     #09
    db "DK SP0",0,0,0,0,0,  #0A
    db "SSA-1 emu",0,0,     #11
    db "DK emu",0,0,0,0,0,  #12
    db "Amdrum",0,0,0,0,0,  #04
    db "LambdaDrum",0,      #0F
    db "MIDI",0,0,0,0,0,0,0,#10
    db "drum arm",0,0,0,     #10   ; 11 characters left no room for the zero
    db "serial",0,0,0,0,0,  #00
    db "echo",0,0,0,0,0,0,0,#10
    db "LED",0,0,0,0,0,0,0,0,#10
    db "DECtalk",0,0,0,0,   #10
    db "Epson",0,0,0,0,0,0, #13

;; ------------------------------------------------------------------- clock

r_saytime: ld a,#DD : jp send
r_saydate: ld a,#DC : jp send
r_saytemp: ld a,#D1 : jp send

;; |TIME[,@h%,@m%,@s%]  -- the LAST parameter is at IX+0, so seconds first.
;;
;; With no parameters it prints instead, like |VERSION and |MODE and |TEMP do.
;; Worth having because @var% needs the variable to exist already, so asking
;; the clock the time from the keyboard was three statements before this.
r_time:
    or a
    jr nz,tm_vars
    ld a,#D3 : call getter : call putdec2
    ld a,':' : call TXT_OUTPUT
    ld a,#D4 : call getter : call putdec2
    ld a,':' : call TXT_OUTPUT
    ld a,#D5 : call getter : call putdec2
    jp crlf
tm_vars:
    ld c,3
    call needc
    ld a,#D5 : call getone0     ; seconds -> IX+0
    ld a,#D4 : call getone2     ; minutes -> IX+2
    ld a,#D3 : jp  getone4      ; hours   -> IX+4

;; |DATE[,@y%,@m%,@d%,@w%]  -- weekday last, so it is at IX+0.
;;
;; Bare, it prints 2026-10-28  Wed. The century is hard-coded, as the DS3231's
;; own year register is two digits and this card is not going to see 2100.
r_date:
    or a
    jr nz,dt_vars
    ld a,'2' : call TXT_OUTPUT
    ld a,'0' : call TXT_OUTPUT
    ld a,#D6 : call getter : call putdec2    ; year
    ld a,'-' : call TXT_OUTPUT
    ld a,#D7 : call getter : call putdec2    ; month
    ld a,'-' : call TXT_OUTPUT
    ld a,#D8 : call getter : call putdec2    ; date
    ld a,' ' : call TXT_OUTPUT
    ld a,' ' : call TXT_OUTPUT
    ld a,#D9 : call getter      ; weekday, 1 = Monday
    and 7
    jr z,crlf                   ; the card could not read the clock
    dec a
    add a,a
    add a,a                     ; four bytes an entry, as |BIGCLOCK has it
    ld hl,daynames
    ld e,a
    ld d,0
    add hl,de
    call puts
    jp crlf
dt_vars:
    ld c,4
    call needc
    ld a,#D9 : call getone0     ; weekday
    ld a,#D8 : call getone2     ; date
    ld a,#D7 : call getone4     ; month
    ld a,#D6 : jp  getone6      ; year

;; One newline, which four routines wanted separately.
crlf:
    ld a,13 : call TXT_OUTPUT
    ld a,10 : jp  TXT_OUTPUT

;; Fetch the getter in A and store it in the parameter at a fixed offset.
getone0:
    push af
    ld l,(ix+0) : ld h,(ix+1)
    jr getone
getone2:
    push af
    ld l,(ix+2) : ld h,(ix+3)
    jr getone
getone4:
    push af
    ld l,(ix+4) : ld h,(ix+5)
    jr getone
getone6:
    push af
    ld l,(ix+6) : ld h,(ix+7)
getone:
    push hl
    pop iy
    pop af
    call getter
    jp storea

;; |SETTIME,h,m,s   -- &DB takes hours, minutes, seconds, in that order.
r_settime:
    ld c,3
    call needc
    ld a,#DB
    call send
    ld a,(ix+4) : call send     ; hours   (first parameter)
    ld a,(ix+2) : call send     ; minutes
    ld a,(ix+0) : jp send       ; seconds

;; |SETDATE,y,m,d,w -- &DA takes YEAR, MONTH, DATE, WEEKDAY.
;; LambdaSpeak 3's README says that in its prose and the opposite in its
;; command table; its own RTC.BAS settles it, and this card follows the
;; program rather than the table.
r_setdate:
    ld c,4
    call needc
    ld a,#DA
    call send
    ld a,(ix+6) : call send     ; year
    ld a,(ix+4) : call send     ; month
    ld a,(ix+2) : call send     ; date
    ld a,(ix+0) : jp send       ; weekday

;; ------------------------------------------------------------ MP3 / serial
;; The MP3 module hangs off the UART, so these all go through serial mode and
;; its own command escape.

;; The MP3 module hangs off the UART and speaks the DFPlayer protocol, so a
;; command is an eight-byte frame and not a byte. The first version of these
;; was written from memory of that protocol and was wrong twice over: it sent
;; bare command bytes, and it sent them after &FF, which inside serial mode
;; introduces a SERIAL-MODE command. `&FF 11` sets the receive cursor. Nothing
;; ever reached the module, which is why |MP3 did not play.
;;
;; The frame is the one the firmware's own ls4_serial_mp3_cmd() sends, which
;; works: 7E FF 06 cmd 00 hi lo EF, no checksum, at 9600 8N1. And the byte for
;; setting the rate is 30, not the 10 used before -- 10 is monitor mode.

;; Enter serial mode and put the line at 9600, which is the module's rate.
;; Done every time, because |MIDISER leaves it at 31250.
mp3open:
    ld a,#F1 : call send        ; serial mode
    ld a,#FF : call send
    ld a,16  : call send        ; DIRECT mode. Without this the bytes only
                                ; accumulate in the card's buffer and never
                                ; reach the UART -- buffered is the default,
                                ; and it is why the frame was silent even once
                                ; it was the right frame.
    ld a,#FF : call send
    ld a,30  : call send        ; set baud...
    ld a,2   : jp send          ; ...index 2 is 9600

;; A = the DFPlayer command, E = its parameter. Plain bytes, so they go out of
;; the UART rather than being read as serial-mode commands.
mp3frame:
    ld d,a
    ld a,#7E : call mp3byte
    ld a,#FF : call mp3byte     ; this one needs doubling -- see below
    ld a,#06 : call mp3byte
    ld a,d   : call mp3byte     ; the command
    ld a,#00 : call mp3byte     ; no feedback
    ld a,#00 : call mp3byte     ; parameter, high
    ld a,e   : call mp3byte     ; parameter, low
    ld a,#EF : jp  mp3byte

;; One byte of payload inside serial mode.
;;
;; &FF is the ESCAPE in there, so a literal 255 has to be written twice. The
;; DFPlayer frame's second byte is &FF, so sending it once meant the card read
;; it as an escape and then obeyed the &06 behind it as serial-mode command 6,
;; "clear the buffer". The module got &7E and a mangled remnant, and |MP3 was
;; silent with a frame that looked perfectly right on the bus.
mp3byte:
    cp #FF
    jr nz,mp3b_one
    call send                   ; the escape; A survives an OUT
mp3b_one:
    jp send

;; |MP3,track
r_mp3:
    ld c,1
    call needc
    ld e,(ix+0)
    call mp3open
    ld a,3                      ; DFPlayer 03: play this track
    jp mp3frame

r_mp3stop:  call mp3open : ld e,0 : ld a,#16 : jp mp3frame
r_mp3pause: call mp3open : ld e,0 : ld a,#0E : jp mp3frame
r_mp3next:  call mp3open : ld e,0 : ld a,#01 : jp mp3frame
r_mp3prev:  call mp3open : ld e,0 : ld a,#02 : jp mp3frame

;; |MP3VOL,n -- 0 to 30.
r_mp3vol:
    ld c,1
    call needc
    ld e,(ix+0)
    call mp3open
    ld a,6                      ; DFPlayer 06: volume
    jp mp3frame

;; |SERIAL,baudindex -- the line at one of the sixteen rates. 2 is 9600,
;; 6 is 31250. Command 30 sets it; 10 would have been monitor mode.
r_serial:
    ld c,1
    call needc
    ld e,(ix+0)
    ld a,#F1 : call send
    ld a,#FF : call send
    ld a,30  : call send
    ld a,e   : jp send

;; -------------------------------------------------------------------- MIDI

;; |MIDI    -- &D0 &42 0, the Ultimate MIDI Card emulation. 31250 implicitly,
;;             both ports decoded, so MIDI IN reads back as well.
r_midi:
    ld a,#42
    jp ext0

;; |MIDISER -- LS3's serial MIDI: serial mode at baud index 6, 31250.
r_midiser:
    ld a,#F1 : call send        ; serial mode
    ld a,#FF : call send
    ld a,16  : call send        ; direct, so notes go out as they are written
    ld a,#FF : call send
    ld a,30  : call send        ; set baud -- 30, not the 10 of monitor mode
    ld a,6   : jp send          ; index 6 is 31250, MIDI

;; |MIDIOFF -- the only way out of either. A bare &FF goes OUT OF THE WIRE as
;; MIDI System Reset rather than resetting the card, so it has to be &FF 20 --
;; and &FF 20 outside serial mode spoke allophone 20, which is how ALFSER
;; came to say "ehy" -- until the firmware learnt to drop a 20 straight
;; after an &FF reset, as LambdaSpeak 3, rebooting, always had. Worth one
;; RSX to never think about again.
;;
;; 20 DECIMAL. LambdaSpeak 3 writes it `&FF 20` and means 255,20, as every
;; program on the demo disc does. This sent #20 -- 32 -- until 2026-11-05,
;; which serial mode takes as the parity command: |MIDIOFF never left serial
;; mode, and the next RSX's first byte became the parity. MIDI mode takes
;; both, so either ROM gets out of that one.
r_midioff:
    ld a,#FF : call send
    ld a,20  : jp send

;; ------------------------------------------------- MIDI from a program
;;
;; |MIDINOTE,channel,note,velocity[,frames]   one note
;; |MIDIPROG,channel,instrument               a Program Change
;; |MIDICC,channel,controller,value           any Control Change
;; |MIDIPANIC                                 All Notes Off, every channel
;;
;; |MIDIPIANO plays by hand; these four let a BASIC program play. Before them
;; the only way to send a note was |MIDI and then three OUTs to &FBEE, which
;; works and reads terribly.
;;
;; **|MIDI FIRST.** These write MIDI bytes and nothing else, exactly as |HIT
;; writes drum parameters and nothing else, and for the same reason: the mode
;; belongs to the card, not to the command. It matters more here than it does
;; for |HIT, because outside MIDI mode a status byte lands in the &8x-&Bx
;; parameter groups -- &90 sets the speech rate -- and the note and velocity
;; behind it are spoken as allophones. So a MIDI program opens with |MIDI and
;; closes with |MIDIOFF.
;;
;; Sending |MIDI's &D0 &42 0 here instead, to make each command
;; self-sufficient, is the obvious idea and does not work: inside MIDI mode
;; &D0 is not a control byte at all, it is Channel Pressure on channel 1, and
;; the byte behind it would be eaten as its value. A mode you are already in cannot be re-entered
;; through a wire that passes every byte through.
;;
;; The instrument is not a parameter of |MIDINOTE. A Program Change is its own
;; message and belongs once per phrase rather than once per note -- sending it
;; with every note reloads the patch between the notes of a chord, and plenty
;; of modules click or cut the release when they do.
;;
;; Velocity 0 is the Note Off. MIDI 1.0 requires every device to accept it,
;; it is what |MIDIPIANO already sends, and it keeps a note to one shape:
;;
;;   |MIDI
;;   |MIDIPROG,1,20          Church Organ on channel 1
;;   |MIDINOTE,1,60,100      middle C, on
;;   |MIDINOTE,1,60,0        and off
;;   |MIDINOTE,1,64,100,25   on, half a second, off -- in one command
;;   |MIDICC,1,7,64          channel volume to half
;;   |MIDIPANIC              if a program stopped with notes still down
;;   |MIDIOFF
;;
;; Channels are 1 to 16 and instruments 1 to 128, the way every chart and
;; every synth's front panel numbers them. Notes, velocities and controller
;; values are masked to 0..127 rather than rejected, because a value with bit
;; 7 set would be read as a STATUS byte by whatever is listening and derail
;; the rest of the stream -- a wrong note is a wrong note, a wrong status byte
;; is every note after it.

;; A = the channel as BASIC gave it, 1..16. Sends the Note On status byte.
mn_status:
    dec a
    and 15
    or #90
    jp send

r_midinote:
    cp 4
    jr z,mn_four
    ld c,3
    call needc
    ld a,(ix+4) : call mn_status
    ld a,(ix+2) : and 127 : call send       ; the note
    ld a,(ix+0) : and 127 : jp send         ; velocity; 0 is the Note Off

;; With a duration: on, wait, off. The wait is MC WAIT FLYBACK and not a delay
;; loop, so it is spent in the CPC's lower ROM -- real silicon -- instead of
;; fetching this loop out of the card for the whole length of the note.
mn_four:
    ld a,(ix+6) : call mn_status
    ld a,(ix+4) : and 127 : call send
    ld a,(ix+2) : and 127 : call send
    ld b,(ix+0)
    inc b                                   ; so that 0 frames waits not at all
mn_wait:
    dec b
    jr z,mn_off
    push bc
    call waitframe                          ; one frame, 1/50 s
    pop bc
    jr mn_wait
mn_off:
    ld a,(ix+6) : call mn_status
    ld a,(ix+4) : and 127 : call send
    xor a       : jp send                   ; velocity 0

;; |MIDIPROG,channel,instrument -- 1..128, as the General MIDI chart numbers
;; them and as |MIDIPIANO shows them.
r_midiprog:
    ld c,2
    call needc
    ld a,(ix+2)
    dec a
    and 15
    or #C0
    call send
    ld a,(ix+0)
    dec a
    and 127
    jp send

;; |MIDICC,channel,controller,value -- the quiet workhorse. 7 is channel
;; volume, 10 pan, 64 the sustain pedal, 1 modulation, 123 All Notes Off.
r_midicc:
    ld c,3
    call needc
    ld a,(ix+4)
    dec a
    and 15
    or #B0
    call send
    ld a,(ix+2) : and 127 : call send
    ld a,(ix+0) : and 127 : jp send

;; |MIDIPANIC -- Controller 123 on all sixteen channels, which is |MIDIPIANO's
;; own f0 key. The command a BASIC program wants after it has stopped with a
;; chord still down.
r_midipanic:
    jp mpn_hush

;; |MIDIPIANO[,instrument[,channel]] -- the CPC's own keyboard, played out of
;; the MIDI port, with the General MIDI instrument selectable while you play.
;;
;; |PIANO's layout note for note, so the two instruments play the same under
;; your hands. What is different is underneath: this one reads the key MATRIX
;; rather than the firmware's character buffer, so it knows when you LET GO.
;;
;; That is the whole reason it exists as its own command. MIDI has no decay:
;; a note sounds from Note On until Note Off, and the PCM piano -- which
;; cannot see a release, because KM READ CHAR reports presses and nothing
;; else -- would leave every organ, string and pad patch droning until the
;; synth was switched off. Reading the matrix costs 38 firmware calls a frame
;; and buys real polyphony: notes last exactly as long as you hold them, and
;; a chord is a chord rather than four samples that happen to overlap.
;;
;; KM TEST KEY reads the state map the firmware's own scanner fills once per
;; frame flyback, which is why this loop waits for flyback too. Polling faster
;; cannot see anything that is not already there -- and the wait is spent in
;; the CPC's LOWER ROM, which is real silicon, so for a good part of every
;; frame the card is not being fetched from at all.
;;
;; A pass costs about 1.4 frames, measured in MAME off this command's own
;; repeat counter: fifty-two KM TEST KEY calls at roughly 150 us each is 8 ms,
;; and then it waits for the flyback it has usually just missed. So the key
;; map is read about 35 times a second and a note starts within one to three
;; frames of the key going down. Redrawing the status line costs about another
;; frame, which is why the instrument repeat below is slower than its frame
;; count suggests.
;;
;; Two things the CPC's keyboard imposes, and both are worth knowing:
;;
;;   * the matrix has no diodes. Three keys that share rows and columns
;;     conjure a fourth, so a dense chord can sound a note you did not play.
;;     That is the machine, not the card -- and f0 is All Notes Off for when
;;     it leaves something hanging.
;;   * the rows overlap at C5 to E5, exactly as |PIANO's do. Hold `,` and `Q`
;;     together and they are the same note twice; let one go and the Note Off
;;     stops the other as well. Harmless, and nobody plays that way on
;;     purpose.
;;
;; A background ROM has no RAM of its own, and this one deliberately reserves
;; none, so the state lives on the stack: twelve bytes pushed on entry, IX
;; pointed at them, popped on the way out. Every firmware entry used in here
;; -- KM TEST KEY, TXT OUTPUT, TXT SET CURSOR, SCR SET MODE, TXT CLEAR WINDOW,
;; MC WAIT FLYBACK -- is documented to corrupt AF, BC, DE and HL and preserve
;; everything else, which is the only reason IX can be trusted across them.
;; HL emphatically cannot, which is what broke |LSHELP once already.
;;
;;   +0..+1   the control keys, one bit each, in mpnctls order
;;   +2..+6   the note keys sounding, one bit each, in mpnkeys order
;;   +7       transpose, signed semitones
;;   +8       the Note On status byte, &90 | (channel-1)
;;   +9       the instrument, 0..127 as the wire wants it
;;   +10      frames until a held control key fires again
;;   +11      set when SPACE or ESC says to leave
;;
;; Note Off is sent as Note On with velocity 0, which MIDI 1.0 requires every
;; device to accept and which keeps the whole command to one status byte.
r_midipiano:
    ld d,1                      ; Acoustic Grand Piano, channel 1
    ld e,1
    or a
    jr z,mpn_ready
    cp 1
    jr z,mpn_one
    ld c,2
    call needc
    ld d,(ix+2)                 ; instrument
    ld e,(ix+0)                 ; channel
    jr mpn_ready
mpn_one:
    ld d,(ix+0)
mpn_ready:
    ;; 1..128 and 1..16 outside, 0..127 and 0..15 on the wire. The outside
    ;; numbering is the one every GM chart and every synth's display uses,
    ;; and |MIDIPIANO,20 ought to be the Church Organ the chart promises.
    ld a,d
    dec a
    and 127
    ld d,a
    ld a,e
    dec a
    and 15
    or #90                      ; Note On, that channel
    ld e,a
    ;; Twelve zero bytes, and IX at them. The parameters have been read out,
    ;; so IX is ours from here.
    ld hl,0
    push hl
    push hl
    push hl
    push hl
    push hl
    push hl
    ld ix,0
    add ix,sp
    ld (ix+8),e
    ld (ix+9),d
    ld a,#42 : call ext0        ; MIDI mode: 31250 baud, both ports decoded
    call mpn_prog               ; and tell the synth what to be
    call page                   ; MODE 2 -- the layout is 54 columns wide
    ld hl,mpntext
    call puts
    call mpn_show

;; One pass a frame: the notes, then the controls, then see if we are done.
mpn_loop:
    call waitframe
    push ix
    pop de
    inc de
    inc de                      ; DE -> +2, the sounding bitmap
    ld hl,mpnkeys
    ld b,38
    ld c,1                      ; the bit inside (DE)
mpn_key:
    push bc
    push de
    push hl
    ld a,(hl)
    call KM_TEST_KEY            ; Zero FALSE if the key is down
    pop hl
    pop de
    pop bc                      ; pops leave the flags alone
    jr nz,mpn_down
    ld a,(de)
    and c
    jr z,mpn_next               ; up, and it was not sounding
    ld a,(de)
    xor c
    ld (de),a
    ld a,0                      ; velocity 0 -- that is the Note Off
    jr mpn_send
mpn_down:
    ld a,(de)
    and c
    jr nz,mpn_next              ; down, and already sounding
    ld a,(de)
    or c
    ld (de),a
    ld a,100
mpn_send:
    push bc
    push de
    push hl
    ld e,a                      ; E = the velocity
    inc hl
    ld a,(hl)                   ; the note this key stands for ...
    add a,(ix+7)                ; ... shifted by the transpose
    cp 128
    jr nc,mpn_sent              ; off the end of MIDI; sound nothing
    ld d,a
    ld a,(ix+8) : call send
    ld a,d      : call send
    ld a,e      : call send
mpn_sent:
    pop hl
    pop de
    pop bc
mpn_next:
    inc hl
    inc hl
    rlc c
    jr nc,mpn_more
    inc de                      ; every eighth key moves on a byte
mpn_more:
    dec b
    jp nz,mpn_key

    ;; The control keys, from the matrix like the notes, with a repeat of our
    ;; own so that holding f6 runs the instruments past.
    ;;
    ;; KM READ CHAR would have given that repeat for free, and it is what
    ;; |PIANO uses, but it cannot be used here: the numeric keypad arrives
    ;; there as BASIC's expansion strings, so f5 reads as "5" -- the same
    ;; character as the 5 that is F sharp. The matrix is the only place the
    ;; keypad can be told apart from the note rows.
    push ix
    pop de                      ; DE -> +0, the control bitmap
    ld hl,mpnctls
    ld b,14
    ld c,1
mpn_c:
    push bc
    push de
    push hl
    ld a,(hl)
    call KM_TEST_KEY
    pop hl
    pop de
    pop bc
    jr nz,mpn_cdown
    ld a,(de)                   ; up: forget it
    and c
    jr z,mpn_cnext
    ld a,(de)
    xor c
    ld (de),a
    jr mpn_cnext
mpn_cdown:
    ld a,(de)
    and c
    jr z,mpn_cfirst
    ld a,(ix+10)                ; held: fire again when the timer runs out
    dec a
    ld (ix+10),a
    jr nz,mpn_cnext
    ld (ix+10),4                ; and then every fourth pass -- which with
    jr mpn_cfire                ; the redraw is five instruments a second
mpn_cfirst:
    ld a,(de)
    or c
    ld (de),a
    ld (ix+10),15               ; fifteen passes, a little over 400 ms, before
                                ; a held key starts repeating
mpn_cfire:
    push bc
    push de
    push hl
    inc hl
    ld a,(hl)
    inc hl
    ld h,(hl)
    ld l,a                      ; HL = this key's handler
    ld de,mpn_cback
    push de                     ; ... which returns to the line below
    jp (hl)
mpn_cback:
    pop hl
    pop de
    pop bc
mpn_cnext:
    inc hl
    inc hl
    inc hl                      ; three bytes an entry
    rlc c
    jr nc,mpn_cmore
    inc de
mpn_cmore:
    dec b
    jp nz,mpn_c

    ;; Leaving is a flag and not a jump out of the loop, because the stack
    ;; carries the twelve bytes of state and they can only be popped from
    ;; here, where nothing else of ours is on it.
    ld a,(ix+11)
    or a
    jp z,mpn_loop
    call mpn_release            ; stop what is sounding ...
    call mpn_hush               ; ... and whatever we lost track of
    ld a,#FF : call send        ; and out of MIDI mode. The &FF goes down the
    ld a,#20 : call send        ; wire as System Reset, which is a fair
                                ; parting gesture; only the &20 is swallowed.
    pop hl
    pop hl
    pop hl
    pop hl
    pop hl
    pop hl                      ; the twelve bytes, exactly as pushed
    ld h,1
    ld l,11
    call TXT_SET_CURSOR
    ld hl,mpnbye
    jp puts

;; ------------------------------------------------------- the control keys

mpn_hquit:
    ld (ix+11),1
    ret

mpn_hoctup:  ld a,(ix+7) : add a,12 : jr mpn_htrans
mpn_hoctdn:  ld a,(ix+7) : sub 12   : jr mpn_htrans
mpn_hsharp:  ld a,(ix+7) : inc a    : jr mpn_htrans
mpn_hflat:   ld a,(ix+7) : dec a
;; A = the transpose we would like. Three octaves either way, which is as far
;; as a keyboard this size needs to reach.
mpn_htrans:
    ld b,a
    add a,36                    ; -36..+36 becomes 0..72 ...
    cp 73                       ; ... and anything else fails unsigned
    ret nc
    push bc
    call mpn_release            ; at the transpose they were played at: a
    pop bc                      ; Note Off has to name the note it stops
    ld (ix+7),b
    ;; A key still held when the transpose changes was just released, so the
    ;; next pass sees it as newly down and sounds it again at the new pitch.
    ;; That falls out of releasing first rather than being arranged, and it is
    ;; the right thing: hold a note, press cursor up, hear it move.
    jp mpn_show

mpn_hinstup: ld a,(ix+9) : inc a   : jr mpn_hinst
mpn_hinstdn: ld a,(ix+9) : dec a   : jr mpn_hinst
mpn_hfamup:  ld a,(ix+9) : add a,8 : jr mpn_hinst
mpn_hfamdn:  ld a,(ix+9) : sub 8
;; The 128 instruments are a ring rather than a line with two dead ends, so
;; this wraps instead of stopping -- hold f6 and the whole General MIDI set
;; goes past under your left hand.
mpn_hinst:
    and 127
    ld (ix+9),a
    call mpn_prog
    jp mpn_show

mpn_hchup: ld a,(ix+8) : inc a : jr mpn_hchan
mpn_hchdn: ld a,(ix+8) : dec a
;; Channel 10 is the General MIDI drum kit, which is why this is worth a key:
;; the same two rows become a drum machine, one percussion instrument per
;; note, and the transpose walks the kit about.
mpn_hchan:
    and 15
    or #90
    ld b,a
    push bc
    call mpn_release            ; the old channel's notes, before it changes
    pop bc
    ld (ix+8),b
    call mpn_prog               ; a channel has its own instrument
    jp mpn_show

mpn_hagain:
    call mpn_prog               ; f5, for a synth that has been reset under us
    jp mpn_show

mpn_hpanic:
    call mpn_release
    call mpn_hush
    jp mpn_show

;; ------------------------------------------------------------- the wire

;; Program Change on the current channel.
mpn_prog:
    ld a,(ix+8)
    and 15
    or #C0
    call send
    ld a,(ix+9)
    jp send

;; Note Off for every key the bitmap says is sounding, and then forget them.
;; Wanted before anything that changes what a Note Off would say -- the
;; transpose, the channel -- and on the way out.
mpn_release:
    push ix
    pop de
    inc de
    inc de
    ld hl,mpnkeys
    ld b,38
    ld c,1
mpn_rel:
    ld a,(de)
    and c
    jr z,mpn_relnext
    push bc
    push de
    push hl
    inc hl
    ld a,(hl)
    add a,(ix+7)
    cp 128
    jr nc,mpn_relsent
    ld d,a
    ld a,(ix+8) : call send
    ld a,d      : call send
    ld a,0      : call send
mpn_relsent:
    pop hl
    pop de
    pop bc
mpn_relnext:
    inc hl
    inc hl
    rlc c
    jr nc,mpn_relmore
    inc de
mpn_relmore:
    dec b
    jr nz,mpn_rel
    ld (ix+2),0
    ld (ix+3),0
    ld (ix+4),0
    ld (ix+5),0
    ld (ix+6),0
    ret

;; Controller 123, All Notes Off, on all sixteen channels.
;;
;; The explicit Note Offs above are the ones a cheap module is certain to
;; obey; this is for the notes we cannot name -- a ghost conjured out of the
;; matrix, or something still sounding on a channel you have since left.
mpn_hush:
    ld b,16
    ld c,#B0
mpn_hushch:
    push bc
    ld a,c   : call send
    ld a,123 : call send
    ld a,0   : call send
    pop bc
    inc c
    dec b
    jr nz,mpn_hushch
    ret

;; ----------------------------------------------------------- the display

;; One status line, rewritten in place at a fixed row.
;;
;; The instrument's NAME is the point of the exercise -- "20" means nothing
;; and "Church Organ" means everything -- and a scrolling log of it would
;; push the key map off the screen within a few presses. Fixed-width fields,
;; so nothing of a longer name survives behind a shorter one.
mpn_show:
    ld h,1
    ld l,9
    call TXT_SET_CURSOR
    ld hl,mpn_lbl1
    call puts
    ld a,(ix+9)
    inc a                       ; 1..128, the way the chart reads
    call putdec3
    ld a,' ' : call TXT_OUTPUT
    ld a,(ix+9)
    call gmname                 ; HL -> its name
    ld b,24                     ; the widest is 23, so the field is 24
mpn_nm:
    ld a,(hl)
    or a
    jr z,mpn_nmpad
    inc hl
    push hl
    push bc
    call TXT_OUTPUT
    pop bc
    pop hl
    dec b
    jr nz,mpn_nm
    jr mpn_nmdone
mpn_nmpad:
    ld a,' '
    push bc
    call TXT_OUTPUT
    pop bc
    dec b
    jr nz,mpn_nmpad
mpn_nmdone:
    ld hl,mpn_lbl2
    call puts
    ld a,(ix+8)
    and 15
    inc a
    call putdec3
    ld hl,mpn_lbl3
    call puts
    ld a,(ix+7)
    call pn_signed              ; the one |PIANO already carries
    ld hl,mpn_pad
    jp puts

;; A = 0..255 in three columns, space-padded, so a number that grows a digit
;; does not shove the fields behind it along.
putdec3:
    cp 100
    jr nc,pd3_go
    push af
    ld a,' ' : call TXT_OUTPUT
    pop af
    cp 10
    jr nc,pd3_go
    push af
    ld a,' ' : call TXT_OUTPUT
    pop af
pd3_go:
    jp putdec

;; A = 0..127, and HL comes back at that instrument's name. A linear skip
;; rather than a table of pointers: 128 pointers are 256 bytes, this runs
;; once a keypress, and the names are variable length anyway.
gmname:
    ld hl,gmnames
    or a
    ret z
    ld b,a
gmn_skip:
    ld a,(hl)
    inc hl
    or a
    jr nz,gmn_skip
    dec b
    jr nz,gmn_skip
    ret

mpntext:
    db "LambdaSpeak AI MIDI piano",13,10
    db "  Z S X D C V G B H N J M , L . ; /          C4 to E5",13,10
    db "  Q 2 W 3 E R 5 T 6 Y 7 U I 9 O 0 P @ - [ ^  C5 to G#6",13,10
    db "  cursor up/down  an octave     left/right  a semitone",13,10
    db "  f4/f6  instrument -1/+1       f2/f8  a GM family -8/+8",13,10
    db "  f7/f9  MIDI channel -1/+1     f5  re-send it  f0  all off",13,10
    db "SPACE leaves.  A note lasts as long as you hold the key.",13,10,0
mpn_lbl1: db "instrument ",0
mpn_lbl2: db "  channel ",0
mpn_lbl3: db "   transpose ",0
mpn_pad:  db "   ",0
mpnbye:
    db "Back to the power-up mode.",13,10,0

;; The CPC key NUMBER, then the MIDI note -- |PIANO's layout exactly. The
;; order here is also the bit order of the sounding bitmap, so nothing may be
;; reordered without reordering those.
mpnkeys:
    ;; the bottom two rows: C4 up to E5
    db 71,60 : db 60,61 : db 63,62 : db 61,63      ; Z S X D
    db 62,64 : db 55,65 : db 52,66 : db 54,67      ; C V G B
    db 44,68 : db 46,69 : db 45,70 : db 38,71      ; H N J M
    db 39,72 : db 36,73 : db 31,74 : db 28,75      ; , L . ;
    db 30,76                                       ; /
    ;; the top two rows: C5 up to G sharp 6
    db 67,72 : db 65,73 : db 59,74 : db 57,75      ; Q 2 W 3
    db 58,76 : db 50,77 : db 49,78 : db 51,79      ; E R 5 T
    db 48,80 : db 43,81 : db 41,82 : db 42,83      ; 6 Y 7 U
    db 35,84 : db 33,85 : db 34,86 : db 32,87      ; I 9 O 0
    db 27,88 : db 26,89 : db 25,90 : db 17,91      ; P @ - [
    db 24,92                                       ; ^

;; Key number, then the handler. Same shape, same bit order as above.
mpnctls:
    db 47 : dw mpn_hquit        ; SPACE leaves
    db 66 : dw mpn_hquit        ; and so does ESC
    db  0 : dw mpn_hoctup       ; cursor up      an octave up
    db  2 : dw mpn_hoctdn       ; cursor down    an octave down
    db  1 : dw mpn_hsharp       ; cursor right   a semitone up
    db  8 : dw mpn_hflat        ; cursor left    a semitone down
    db  4 : dw mpn_hinstup      ; f6   the next instrument
    db 20 : dw mpn_hinstdn      ; f4   the one before
    db 11 : dw mpn_hfamup       ; f8   eight on, a GM family
    db 14 : dw mpn_hfamdn       ; f2   eight back
    db  3 : dw mpn_hchup        ; f9   the next MIDI channel
    db 10 : dw mpn_hchdn        ; f7   the one before
    db 12 : dw mpn_hagain       ; f5   send the Program Change again
    db 15 : dw mpn_hpanic       ; f0   All Notes Off

;; General MIDI level 1, in order, zero-terminated. The names are the chart's
;; own, because the whole point is that the number on the screen matches the
;; number in the synth's manual.
gmnames:
    db "Acoustic Grand Piano",0
    db "Bright Acoustic Piano",0
    db "Electric Grand Piano",0
    db "Honky-tonk Piano",0
    db "Electric Piano 1",0
    db "Electric Piano 2",0
    db "Harpsichord",0
    db "Clavi",0
    db "Celesta",0
    db "Glockenspiel",0
    db "Music Box",0
    db "Vibraphone",0
    db "Marimba",0
    db "Xylophone",0
    db "Tubular Bells",0
    db "Dulcimer",0
    db "Drawbar Organ",0
    db "Percussive Organ",0
    db "Rock Organ",0
    db "Church Organ",0
    db "Reed Organ",0
    db "Accordion",0
    db "Harmonica",0
    db "Tango Accordion",0
    db "Acoustic Guitar (nylon)",0
    db "Acoustic Guitar (steel)",0
    db "Electric Guitar (jazz)",0
    db "Electric Guitar (clean)",0
    db "Electric Guitar (muted)",0
    db "Overdriven Guitar",0
    db "Distortion Guitar",0
    db "Guitar Harmonics",0
    db "Acoustic Bass",0
    db "Electric Bass (finger)",0
    db "Electric Bass (pick)",0
    db "Fretless Bass",0
    db "Slap Bass 1",0
    db "Slap Bass 2",0
    db "Synth Bass 1",0
    db "Synth Bass 2",0
    db "Violin",0
    db "Viola",0
    db "Cello",0
    db "Contrabass",0
    db "Tremolo Strings",0
    db "Pizzicato Strings",0
    db "Orchestral Harp",0
    db "Timpani",0
    db "String Ensemble 1",0
    db "String Ensemble 2",0
    db "Synth Strings 1",0
    db "Synth Strings 2",0
    db "Choir Aahs",0
    db "Voice Oohs",0
    db "Synth Voice",0
    db "Orchestra Hit",0
    db "Trumpet",0
    db "Trombone",0
    db "Tuba",0
    db "Muted Trumpet",0
    db "French Horn",0
    db "Brass Section",0
    db "Synth Brass 1",0
    db "Synth Brass 2",0
    db "Soprano Sax",0
    db "Alto Sax",0
    db "Tenor Sax",0
    db "Baritone Sax",0
    db "Oboe",0
    db "English Horn",0
    db "Bassoon",0
    db "Clarinet",0
    db "Piccolo",0
    db "Flute",0
    db "Recorder",0
    db "Pan Flute",0
    db "Blown Bottle",0
    db "Shakuhachi",0
    db "Whistle",0
    db "Ocarina",0
    db "Lead 1 (square)",0
    db "Lead 2 (sawtooth)",0
    db "Lead 3 (calliope)",0
    db "Lead 4 (chiff)",0
    db "Lead 5 (charang)",0
    db "Lead 6 (voice)",0
    db "Lead 7 (fifths)",0
    db "Lead 8 (bass+lead)",0
    db "Pad 1 (new age)",0
    db "Pad 2 (warm)",0
    db "Pad 3 (polysynth)",0
    db "Pad 4 (choir)",0
    db "Pad 5 (bowed)",0
    db "Pad 6 (metallic)",0
    db "Pad 7 (halo)",0
    db "Pad 8 (sweep)",0
    db "FX 1 (rain)",0
    db "FX 2 (soundtrack)",0
    db "FX 3 (crystal)",0
    db "FX 4 (atmosphere)",0
    db "FX 5 (brightness)",0
    db "FX 6 (goblins)",0
    db "FX 7 (echoes)",0
    db "FX 8 (sci-fi)",0
    db "Sitar",0
    db "Banjo",0
    db "Shamisen",0
    db "Koto",0
    db "Kalimba",0
    db "Bag pipe",0
    db "Fiddle",0
    db "Shanai",0
    db "Tinkle Bell",0
    db "Agogo",0
    db "Steel Drums",0
    db "Woodblock",0
    db "Taiko Drum",0
    db "Melodic Tom",0
    db "Synth Drum",0
    db "Reverse Cymbal",0
    db "Guitar Fret Noise",0
    db "Breath Noise",0
    db "Seashore",0
    db "Bird Tweet",0
    db "Telephone Ring",0
    db "Helicopter",0
    db "Applause",0
    db "Gunshot",0

;; ---------------------------------------------------------------- PlayCity
;;
;; |PLAYCITY,n      1 switches the emulation on, 0 off
;; |PCINFO          what it is doing: on/off, clock, whether anything played
;; |PCCLOCK,index   the PSG clock. 1 is the CPC; it powers up at 2 MHz
;; |PCREG,chip,reg,value     one PSG register
;; |PCNOTE,chip,chan,period,vol   a note, without the register arithmetic
;; |PCOFF           silence both chips, keeping the clock
;;
;; Six commands, and the reason for each is worth stating because PlayCity
;; needs almost nothing from a ROM: a tune is played by a replayer writing
;; the ports directly, and none of this is in its way.
;;
;; What a ROM IS for is the things a replayer never does -- switching the
;; emulation off when real hardware is in the chain, saying what state it is
;; in when nothing can be heard, and letting someone try a note from BASIC
;; without looking up which of &F888 and &F988 is select and which is write.
;;
;; The ports are PlayCity's own, so these are OUTs and not card commands.
;; Only |PLAYCITY and |PCINFO go through &FBEE, because "are you on" has no
;; port of its own to ask.
;;
;;   &F988 / &F888   left  PSG, select / write
;;   &F984 / &F884   right PSG, select / write
;;   &F880           CTC channel 0: &7F, then the clock index
;;
;; Select and write are the SAME low byte with the high byte one apart, which
;; is why Arkos does `ld bc,#F988 : out (c),h : dec b : out (c),l`. Worth
;; knowing before reading what follows.

;; A = the register, C' = ... no: E = register, D = value, and chip in B.
;; Writes one PSG register. Chip 0 is the left PSG, anything else the right.
pc_reg:
    ld a,b
    or a
    jr nz,pc_right
    ld bc,#F988 : out (c),e     ; left: select
    ld b,#F8    : out (c),d     ; `dec b`, exactly as Arkos does it
    ret
pc_right:
    ld bc,#F984 : out (c),e     ; right: select
    ld b,#F8    : out (c),d
    ret

;; |PLAYCITY,n -- and this is the one command that is not optional. &F8xx is
;; the CPC's general expansion range, so a real PlayCity, or anything else
;; living there, has to be able to tell this card to let go of the ports.
r_playcity:
    ld c,1
    call needc
    ld a,#43 : call extx        ; &D0 &43, then 0 off or 1 on
    ld a,(ix+0)
    and 1
    jp send

;; |PCOFF -- silence without forgetting the clock. A reset would put the
;; chips back to 2 MHz and the next tune would start a key out.
r_pcoff:
    ld a,#43 : call extx
    ld a,2   : jp send

;; |PCCLOCK,index -- 0 to 15, and 1 is the CPC's 1 MHz. Out of reset the
;; chips run at 2 MHz and sound like an Atari ST; no index selects that
;; again. A PlayCity reset does -- &F8FF, which AMSDOS writes at every boot,
;; so resetting the CPC is the way back to it.
r_pcclock:
    ld c,1
    call needc
    ld bc,#F880
    ld a,#7F
    out (c),a                   ; select the clock generator ...
    ld a,(ix+0)
    and #0F
    out (c),a                   ; ... then the index
    ret

;; |PCREG,chip,reg,value
r_pcreg:
    ld c,3
    call needc
    ld b,(ix+4)                 ; chip
    ld e,(ix+2)                 ; register
    ld d,(ix+0)                 ; value
    jp pc_reg

;; |PCNOTE,chip,channel,period,volume -- channel 0-2, period the same
;; twelve-bit number the CPC's own SOUND takes (239 is middle C at the CPC
;; clock), volume 0-15. Enables the tone and nothing else.
;;
;; Here so that a demo program reads as music rather than as register
;; arithmetic: without it every note is five |PCREGs and the reader has to
;; know that register 7 disables with a ONE.
r_pcnote:
    ld c,4
    call needc
    ;;  Every RSX parameter is TWO bytes, so four of them run from (ix+6)
    ;;  down to (ix+0) -- chip, channel, period, volume -- and a period of
    ;;  239 is (ix+2)=&EF with (ix+3)=&00 above it. Written as though there
    ;;  were five parameters, this put the period's bytes in the wrong
    ;;  registers and played the left chip's note on the right one. MAME's
    ;;  port trace is what showed it.
    ld a,(ix+4)
    and 3
    ld c,a                      ; C = channel, carried across the writes
    ;; period low -> register 0, 2 or 4
    ld a,c : add a,a : ld e,a
    ld d,(ix+2)
    ld b,(ix+6)
    push bc : call pc_reg : pop bc
    ;; period high -> register 1, 3 or 5, four bits of it
    ld a,c : add a,a : inc a : ld e,a
    ld a,(ix+3) : and #0F : ld d,a
    ld b,(ix+6)
    push bc : call pc_reg : pop bc
    ;; amplitude -> register 8, 9 or 10
    ld a,c : add a,8 : ld e,a
    ld a,(ix+0) : and #0F : ld d,a
    ld b,(ix+6)
    push bc : call pc_reg : pop bc
    ;; Register 7 enables with a ZERO, which is the thing everyone gets
    ;; backwards: &3F is everything off, and clearing one bit turns that one
    ;; tone ON. So build 1<<channel, invert it, keep six bits.
    ld a,1
    inc c
pcn_shift:
    dec c
    jr z,pcn_got
    add a,a
    jr pcn_shift
pcn_got:
    cpl
    and #3F
    ld d,a
    ld e,7
    ld b,(ix+6)
    jp pc_reg

;; |PCINFO -- the display. &D0 &44 0 answers one byte: bit 0 on, bit 1 something
;; has been written, the high nibble the clock index with &F meaning "never
;; set, so still at the 2 MHz it powers up with".
r_pcinfo:
    ld a,#44 : call extx
    xor a                       ; the argument byte is what asks
    call getter
    ld e,a
    push de
    ld hl,pci_1
    call puts
    pop de
    push de
    bit 0,e
    ld hl,pci_on
    jr nz,pci_p1
    ld hl,pci_off
pci_p1:
    call puts
    pop de
    push de
    ld hl,pci_2
    call puts
    pop de
    push de
    ld a,e
    rrca : rrca : rrca : rrca
    and #0F
    cp #0F
    jr nz,pci_idx
    ld hl,pci_2mhz              ; never set
    call puts
    jr pci_act
pci_idx:
    call putdec
    ld hl,pci_3
    call puts
pci_act:
    pop de
    ld hl,pci_quiet
    bit 1,e
    jr z,pci_p2
    ld hl,pci_used
pci_p2:
    call puts
    jp crlf

pci_1:    db "PlayCity: ",0
pci_on:   db "on",0
pci_off:  db "OFF",0
pci_2:    db ", clock ",0
pci_3:    db " (1 is the CPC)",0
pci_2mhz: db "2 MHz, as at reset -- ST pitch",0
pci_quiet: db ", nothing played yet",0
pci_used:  db ", playing",0

;; ------------------------------------------------------------------ rhythm

;; |HIT,channel,a,b,c -- fire one drum.
;;
;; A hit is FOUR parameters and every one is preceded by a 0. That separator
;; is what lets a parameter hold any value 1..255 without colliding with the
;; control bytes, and it is why no parameter may be 0 -- reproduced from
;; LambdaSpeak 3 exactly, so the same kits and the same programs work.
;;
;; What the three after the channel mean depends on the mode the card is in:
;;
;;   |DRUMOLD / |DRUMHZ   start page, number of pages, speed
;;   |DRUM (note mode)    sample (1-based), note, velocity (1..255)
;;
;; Channel 8 is special in the four-channel modes: it fires an SP0256
;; allophone instead of a voice, the allophone being the second parameter.
;; Note mode has eight real voices, so there 8 is just voice 8.
;;
;; Channel 255 means "leave the mode" on the wire. The card once did that with
;; its full reset, which deselected the ROM this code runs from, so it was
;; never offered here; the firmware now enters the power-up mode instead,
;; safely, and |PIANO sends it on the way out. |RESET is still the way to
;; leave a drum mode from BASIC.
r_hit:
    ld c,4
    call needc
    ld a,0      : call send     ; the separator before every parameter
    ld a,(ix+6) : call send     ; channel        (the first parameter)
    ld a,0      : call send
    ld a,(ix+4) : call send
    ld a,0      : call send
    ld a,(ix+2) : call send
    ld a,0      : call send
    ld a,(ix+0) : jp  send      ; the fourth completes it and it fires

;; |DRUM,voices   -- &C1 + a voice count, note and velocity.
r_drum:
    ld c,1
    call needc
    ld a,#C1 : call send
    ld a,(ix+0) : jp send

;; |DRUMHZ,voices -- &C0 + a voice count, rate given as Hz/125.
r_drumhz:
    ld c,1
    call needc
    ld a,#C0 : call send
    ld a,(ix+0) : jp send

;; |DRUMOLD,channels -- LambdaSpeak 3's &FA-&FD, one to four channels.
r_drumold:
    ld c,1
    call needc
    ld a,(ix+0)
    or a
    jr nz,dro_ok
    inc a                       ; 0 channels is not a thing; treat it as 1
dro_ok:
    dec a                       ; &FA is ONE channel, so 1..4 -> &FA..&FD.
    and 3                       ; It read 2 as &FC, which is three channels.
    add a,#FA
    jp send

r_amdrum:
    ld a,#E3
    jp send

;; --------------------------------------------------------------- PCM store
;; &F9 uploads quietly, &FE uploads and plays as it goes, &F7 reads back.
;; Each takes a start page and a page count, then 512 bytes a page -- and
;; doing that loop in Z80 rather than in BASIC is the point of these.

;; E = the command byte. |xxx,page,pages,addr
pcmxfer:
    ld c,3
    call needc
    ;; 127 pages is as many as one call can move. The byte counter has to be
    ;; DE -- OUT (C),A needs all sixteen bits of BC for the port -- and
    ;; pages*512 leaves 16 bits at 128, where `sla d` would drop the carry and
    ;; hand the loop a count of 0: it would then send 65536 bytes while the
    ;; card waited for 65024. Clamp instead, and a second call moves the rest.
    ld a,(ix+2)
    cp 128
    jr c,px_ok
    ld a,127
px_ok:
    push af                     ; `send` needs BC, so not B; and AF is cheap
    ld a,e
    call send
    ld a,(ix+4) : call send     ; start page   (first parameter)
    pop af
    push af
    call send                   ; page count, as clamped
    pop af
    ;; HL = the address, DE = the byte count.
    ld d,a
    ld e,0                      ; DE = pages * 256 ...
    sla d                       ; ... doubled is pages * 512
    ld l,(ix+0) : ld h,(ix+1)
    ret

;; |PCMUP,page,pages,addr -- send the bytes.
r_pcmup:
    ld e,#F9
    call pcmxfer
pcm_send:
    ld bc,SSA1
pcm_out:
    ld a,(hl)
    out (c),a
    inc hl
    dec de                      ; DEC DE sets no flags, hence the OR below
    ld a,d
    or e
    jr nz,pcm_out
    ret

;; |PCMPLAY,page,pages,rate -- play pages that are ALREADY in the store.
;;
;; It used to be &FE, which is LambdaSpeak 3's "upload this and play it" --
;; so it wanted page, pages AND a RAM address, and |PCMPLAY,180,68 answered
;; "Bad parameter count". The name promised something it did not do: nothing
;; called PLAY should need to be handed the data.
;;
;; So it plays from the store, which is what |PCMUP put there, and the third
;; parameter is the rate rather than an address -- in the Hz/125 the rest of
;; the card uses, 128 being 16 kHz. &FE is not sent at all now; |PCMUP then
;; |PCMPLAY does the same job in two honest steps, and the firmware keeps &FE
;; for LambdaSpeak 3 software that sends it.
;;
;; Underneath it is rate mode and one hit, which is also what GHOST.BAS
;; option 5 does by hand -- the point of the RSX is not having to know that.
r_pcmplay:
    ld c,3
    call needc
    ld a,#C0 : call send        ; rate mode ...
    ld a,1   : call send        ; ... one voice
    ld a,0   : call send
    ld a,1   : call send        ; channel 1
    ld a,0   : call send
    ld a,(ix+4) : call send     ; start page   (the first parameter)
    ld a,0   : call send
    ld a,(ix+2) : call send     ; how many
    ld a,0   : call send
    ld a,(ix+0) : jp send       ; rate / 125, and the fourth fires it

;; |PCMGET,page,pages,addr -- read them back into RAM.
;;
;; This WRITES to CPC memory, which makes the address matter far more than it
;; does for |PCMUP, where a wrong one only reads rubbish. Lower HIMEM first:
;;
;;     MEMORY &3FFF : |PCMGET,180,34,&4000
;;
;; Without the MEMORY, &4000 is in the middle of BASIC's own variables and
;; program, and 17 KB of sample data lands on top of them -- the screen fills
;; with rubbish and the CPC dies. That is what Mike saw, and the command did
;; exactly what it was told.
;;
;; The top end is checkable from here, so it is checked: a transfer that would
;; reach &C000 is refused before the card is told anything, because that is
;; the screen and the firmware's own variables above it. The bottom end is
;; not -- HIMEM lives in the firmware's workspace and reading it is not worth
;; the portability -- so the message says what to do instead.
r_pcmget:
    ld c,3
    call needc
    push af                     ; the count, because pcmxfer checks it too
    ld a,(ix+2)                 ; pages, clamped the same way pcmxfer does
    cp 128
    jr c,pg_ok
    ld a,127
pg_ok:
    ld d,a
    ld e,0
    sla d                       ; DE = pages * 512
    ld l,(ix+0) : ld h,(ix+1)   ; HL = where it is going
    add hl,de
    jr c,pg_bad                 ; wrapped past &FFFF
    ld a,h
    cp #C0
    jr nc,pg_bad
    pop af
    ld e,#F7
    call pcmxfer
    jp pcm_in
pg_bad:
    pop af
    ld hl,pcm_oops
    jp puts

pcm_oops:
    db "That would run into the screen.",13,10
    db "Lower HIMEM first:",13,10
    db "  MEMORY &3FFF",13,10
    db "  |PCMGET,page,pages,&4000",13,10,0

pcm_in:
    ld bc,SSA1
pcm_in_loop:
    in a,(c)
    ld (hl),a
    inc hl
    dec de
    ld a,d
    or e
    jr nz,pcm_in_loop
    ret

r_pcmerase:
    ld a,#F8
    jp send

;; |PCMTEST -- the gong from the boot greeting, which is synthesised on the
;; card. It exercises the PCM path end to end without a kit uploaded and
;; without DECtalk, which is what a PCM test should do.
;;
;; LambdaSpeak 3's |PCMTEST played a recorded clip -- three of them live in
;; its firmware, 13191, 8756 and 5853 samples of PROGMEM on a 64 KB part,
;; which shows what they thought of the feature. Those samples are TFM's and
;; not ours to ship, and this card already synthesises a gong, so it plays
;; that instead.
;;
;; The byte is &C2, which is LS3's own |PCMTEST byte and is unimplemented on
;; this card -- so implementing it there both gives this RSX something to
;; call AND stops LS3.ROM's |PCMTEST doing nothing or resetting the card.
;; The firmware case exists now: &C2 plays the boot greeting's gong
;; (greet_chime()), which needs no uploaded kit and no DECtalk.
r_pcmtest:
    ld a,#C2
    jp send

;; |PCMDEF,sample,page,pages,rate,root -- tell note mode what a sample IS.
;;
;; |PCMUP puts bytes in the store and says nothing about them. Note mode needs
;; more than that: to play a sample at a given note it has to know the rate it
;; was recorded at and the note it sounds at when played at that rate. Without
;; those two the card has the data and will not play it.
;;
;; Two hits on the wire, because a hit carries four parameters and this needs
;; five -- channel 9 for where it lives, channel 10 for what it sounds like.
;; Note mode is entered first, so this is also the one command you need before
;; |HIT or |PIANO will do anything with a freshly uploaded sample.
;;
;;   rate   in Hz/125, as |DRUMHZ takes it: 128 is 16 kHz, 88 is 11 kHz
;;   root   the MIDI note it sounds at when played at that rate; 60 is C4
;;
;; The card writes the definition to its own flash, so it survives a reset and
;; a power cycle -- define a sample once and |PIANO will find it next time.
r_pcmdef:
    ld c,5
    call needc
    ld a,#C1 : call send        ; note mode ...
    ld a,8   : call send        ; ... with all eight voices
    ld a,0   : call send
    ld a,9   : call send        ; channel 9: where it lives
    ld a,0   : call send
    ld a,(ix+8) : call send     ; sample      (the first parameter)
    ld a,0   : call send
    ld a,(ix+6) : call send     ; start page
    ld a,0   : call send
    ld a,(ix+4) : call send     ; page count
    ld a,0   : call send
    ld a,10  : call send        ; channel 10: what it sounds like
    ld a,0   : call send
    ld a,(ix+8) : call send     ; the same sample
    ld a,0   : call send
    ld a,(ix+2) : call send     ; native rate / 125
    ld a,0   : call send
    ld a,(ix+0) : jp send       ; root note -- and this one commits it

;; |PIANO[,sample] -- a polyphonic PCM keyboard, played from the CPC's own
;; keys. Defaults to sample 1.
;;
;; Note mode already is a polyphonic sampler: eight voices, each hit pitched
;; to a MIDI note. All that was missing was something to play it, so this is a
;; keyboard and nothing else -- no new protocol, no new control byte.
;;
;; Polyphony comes from the voices sustaining, not from reading several keys at
;; once. KM READ CHAR hands over one character at a time, but a chord's keys
;; arrive within a pass or two of this loop -- microseconds apart against a
;; sample that lasts tenths of a second -- so the notes overlap and you hear
;; the chord. Reading the key matrix instead would mean tracking which keys
;; were down last time round, and a ROM has nowhere to keep that.
;;
;; The voice is the note modulo eight rather than a round robin, which is also
;; why no state is needed: a chord's notes land on different voices, and
;; repeating one note retriggers the voice it already had, which is what
;; retriggering should do.
;;
;; The layout is a tracker's, and it runs to the end of both rows:
;;
;;   lower  Z S X D C V G B H N J M , L . ; /        C4 up to E5
;;   upper  Q 2 W 3 E R 5 T 6 Y 7 U I 9 O 0 P @ - [ ^   C5 up to G#6
;;
;; The whites come off the two letter rows and the blacks off the row above --
;; and a black only appears where there IS one. That is why it is `U I` and
;; not `U 8 I`: between B and C there is no black key, so 8 and 4 and 1 do
;; nothing, exactly as they do nothing on a piano. The same gap puts no key
;; between E and F, which is why `C V` and `E R` are adjacent.
;;
;; The rows overlap by a fifth, C5 to E5, which is how trackers have always
;; done it and is useful: a chord can be spread across both hands.
;;
;; SPACE leaves. That is why SPACE is not a key here and Q is -- quitting on Q
;; would cost the upper row its tonic.
r_piano:
    ld d,1                      ; the sample, if none is given
    or a
    jr z,pn_go
    ld c,1
    call needc
    ld d,(ix+0)
    ld a,d
    or a
    jr nz,pn_go
    ld d,1                      ; sample 0 is not a thing: 1-based on the wire
pn_go:
    ld e,0                      ; and no transpose, to start with
    ld a,#C1 : call send        ; note mode ...
    ld a,8   : call send        ; ... eight voices
    ;;  MODE 2, because the layout is 54 columns and MODE 1 is 40.
    ;;
    ;;  Worth doing HERE and not in the one-line messages elsewhere: changing
    ;;  the mode clears the screen, and this command owns the screen for as
    ;;  long as it runs -- same as |BIGCLOCK, |LSAIHELP and |LSINFO. A command
    ;;  that prints a note in passing must FIT instead, because wrapping is
    ;;  survivable and wiping what somebody was looking at is not.
    push de
    call page
    ld hl,pianotext
    call puts
    pop de
pn_loop:
    push de
    call KM_READ_CHAR           ; carry set and A = the key, if one is waiting
    pop de
    jr nc,pn_loop
    cp ' '
    jp z,pn_quit                ; jp, not jr: the transpose block is between
    cp 252                      ; ESC, for anyone who expects it to work
    jp z,pn_quit
    ;; The cursor keys transpose: up and down by an octave, left and right by
    ;; one semitone. Not a luxury -- the rate a sample was recorded at is a
    ;; guess until somebody hears it, and |PCMDEF's root note is the only
    ;; thing that fixes a wrong guess. This is how you find the right one
    ;; without leaving the keyboard. Ghostbusters wanted an octave down.
    cp 240 : jr z,pn_up
    cp 241 : jr z,pn_down
    cp 242 : jr z,pn_flat
    cp 243 : jr z,pn_sharp
    ;; Letters come back lower case unless Shift is down, so accept both.
    cp 'A'
    jr c,pn_nocase
    cp 'Z'+1
    jr nc,pn_nocase
    add a,32
pn_nocase:
    ld b,a
    ld hl,pianokeys
pn_scan:
    ld a,(hl)
    or a
    jr z,pn_loop                ; not one of ours; ignore it
    cp b
    jr z,pn_found
    inc hl
    inc hl
    jr pn_scan
pn_found:
    inc hl
    ld a,(hl)                   ; the note this key stands for ...
    add a,e                     ; ... shifted by the transpose
    jp m,pn_loop                ; off the bottom; a note is 1..127
    or a
    jr z,pn_loop                ; and 0 is the separator, never a note
    ld h,a                      ; H = the note. HL is free now.
    and 7
    inc a
    ld l,a                      ; L = the voice, 1 to 8
    ;; 0, voice, 0, sample, 0, note, 0, velocity -- every parameter needs its
    ;; separator, and none of the four may be 0. `send` leaves DE and HL
    ;; alone, which is the whole reason the note and voice can live there.
    ld a,0   : call send
    ld a,l   : call send
    ld a,0   : call send
    ld a,d   : call send
    ld a,0   : call send
    ld a,h   : call send
    ld a,0   : call send
    ld a,100 : call send        ; velocity; 0 would stall the parser
    jr pn_loop

pn_up:    ld a,e : add a,12 : jr pn_trans
pn_down:  ld a,e : sub 12   : jr pn_trans
pn_sharp: ld a,e : inc a    : jr pn_trans
pn_flat:  ld a,e : dec a    : jr pn_trans

;; A = the transpose we would like. Three octaves either way, which is as far
;; as the resampler stays recognisable.
pn_trans:
    ld b,a
    add a,36                    ; -36..+36 becomes 0..72 ...
    cp 73                       ; ... and anything else fails unsigned
    jp nc,pn_loop               ; jp, not jr: pn_loop is 160-odd bytes back
    ld e,b
    push de
    ld hl,pn_tmsg
    call puts
    pop de
    push de
    ld a,e
    call pn_signed              ; putdec uses DE, hence the push
    pop de
    push de
    ld a,13 : call TXT_OUTPUT
    ld a,10 : call TXT_OUTPUT
    pop de
    jp pn_loop

;; A = a signed byte, printed with its sign.
pn_signed:
    or a
    jr z,pns_zero
    jp p,pns_plus
    neg
    push af
    ld a,'-' : call TXT_OUTPUT
    pop af
    jp putdec
pns_plus:
    push af
    ld a,'+' : call TXT_OUTPUT
    pop af
    jp putdec
pns_zero:
    ld a,'0'
    jp TXT_OUTPUT

pn_quit:
    ld a,0   : call send
    ld a,255 : call send        ; the documented escape: leave the mode
    ld hl,pianobye
    jp puts

pianotext:
    db "LambdaSpeak AI PCM piano",13,10
    db "  Z S X D C V G B H N J M , L . ; /          C4 to E5",13,10
    db "  Q 2 W 3 E R 5 T 6 Y 7 U I 9 O 0 P @ - [ ^  C5 to G#6",13,10
    db "  cursor up/down  an octave     left/right  a semitone",13,10
    db "SPACE leaves.  |PCMDEF first, or nothing sounds.",13,10,0
pn_tmsg:
    db "transpose ",0
pianobye:
    db "Back to the power-up mode.",13,10,0

;; Character, then the MIDI note. A zero ends it, and the scan is linear, so
;; the order here is only for reading. Letters are folded to lower case before
;; the lookup; the punctuation is taken as it comes.
pianokeys:
    ;; the bottom two rows: C4 up to E5
    db "z",60 : db "s",61 : db "x",62 : db "d",63
    db "c",64 : db "v",65 : db "g",66 : db "b",67
    db "h",68 : db "n",69 : db "j",70 : db "m",71
    db ",",72 : db "l",73 : db ".",74 : db ";",75
    db "/",76
    ;; the top two rows: C5 up to G sharp 6
    db "q",72 : db "2",73 : db "w",74 : db "3",75
    db "e",76 : db "r",77 : db "5",78 : db "t",79
    db "6",80 : db "y",81 : db "7",82 : db "u",83
    db "i",84 : db "9",85 : db "o",86 : db "0",87
    db "p",88 : db "@",89 : db "-",90 : db "[",91
    db "^",92
    db 0

;; --------------------------------------------------------------- ROM slots

;; |ROMUP,slot,addr -- 16 KB from RAM into one of the card's eight slots.
;; A CPC reprogramming its own expansion ROM board, with no programmer.
;;
;; NOT the slot you are running from. The card refuses that one and says so,
;; because rewriting it changes the code underneath the program doing the
;; rewriting, and no amount of deferring the flash write makes that safe.
;; With LSAI.ROM in slot 6, every slot but that one is writable.
;;
;; The new image is served the moment the last byte arrives: the card writes
;; the SRAM image the bus actually reads and commits it to flash afterwards,
;; when nothing is being fetched or spoken. Its RSXs are another matter -- the
;; CPC learns those only in the ROM walk at a reset, and a silent slot needs
;; |ROMNUM first.
;;
;; This had its own bug, and a bad one -- it set DE to the port and used BC as
;; the byte counter, but OUT (C),A takes the port from BC. So it wrote the
;; image to ports &4000 down to &0001: the gate array, the CRTC, the PPI,
;; everything. It could never have done anything but destroy the machine.
;; The counter belongs in DE, which is exactly what pcm_send already does, so
;; this now uses it rather than keeping a second copy of the same loop.
r_romup:
    ld c,2
    call needc
    ld a,#F6 : call send
    ld a,(ix+2) : call send     ; the slot
    ld l,(ix+0) : ld h,(ix+1)   ; HL = where the image is
    ld de,#4000                 ; DE = 16 KB, because BC is the port
    jp pcm_send

;; |ROMNUM,slot,number -- arm a slot at a ROM number, or 255 to silence it.
;; This changes the ROM map, and doing that under a running CPC is documented
;; as crashing it, so say so rather than pretend otherwise.
r_romnum:
    ld c,2
    call needc
    ld a,#D0
    call send
    ld a,(ix+2) : call send     ; slot
    ld a,(ix+0) : call send     ; number
    ld hl,msg_romnum
    jp puts

msg_romnum:
    db "Slot set. Reset the CPC -- it reads",13,10
    db "the ROM list only at boot.",13,10,0


;; ------------------------------------------------------------ flash discs
;; |LOADFLASHDISC,n  flash disc n into the drive
;; |SAVEFLASHDISC,n  the drive's disc into slot n (1-54)
;; |FLASHDISC        the drive's disc back into the slot it came from
;; |FLASHDISCS       what the slots hold, and which one is in the drive
;; |ERASEFLASHDISC,n delete flash disc n, and free every slot it used
;;
;; The card keeps up to 54 disc images in its own flash, and the drive is a
;; working copy of one of them in PSRAM: fast, written in place by SAVE, and
;; lost in a power cut. firmware/flashdisc.c has the rest. Loading another
;; disc writes the one in the drive back first if it has changed, the way
;; ejecting a real disc keeps what was written to it.
;;
;;   &D0 &80+sub n   ask; answered as a getter, 0 accepted, else the reason
;;               1 load  2 save  3 slot info  4 erase  5 label length
;;               6 next char
;;               7 the drive's slot  8 has it changed
;;   &D0 &80 0   how the job is going: 0 done, 1 working, else the reason
;;
;; Under &D0 -- whose first byte is otherwise a ROM slot, 0-7 -- because &F2
;; and &F3, which this used for a day, are LambdaSpeak 3 commands: TFM's
;; |GETFMODE sends &F2, and the bytes after it became "erase flash disc n".
;;
;; The job runs on the card and these wait for it, and the two take turns:
;; this polls the job every 100 ms, and the card starts a sector erase only in the
;; 5-30 ms after a poll, so the erase is over before the next one. A poll that
;; collides anyway can time out (255) or read a leftover byte of an earlier
;; reply -- |SAVEFLASHDISC,5 once read "9" over a save that had worked. So a
;; value that is not a status is noise, and a "done" or an error counts only
;; when two polls in a row agree.

;; Read away whatever an earlier, abandoned reply left queued in the card.
;; A getter that times out part way leaves the tail of its reply in the FIFO,
;; and the next getter reads that tail first and takes a leftover for its
;; answer -- which is how |LOADFLASHDISC came to say "this card has no flash
;; discs" after a save had collided with its polls. Eight reads, a pace
;; apart, so the card can advance what it is serving between them.
fd_drain:
    push bc
    ld bc,SSA1
    ld a,8
fd_dr:
    push af
    in a,(c)
    call pace
    pop af
    dec a
    jr nz,fd_dr
    pop bc
    ret

;; E = sub, D = slot -> A = the card's answer. Everything else preserved
;; except BC and HL, which send and getter use.
;;
;; fd_ask_nd skips the drain. That is eight paced reads, about 7 ms -- most
;; of what one question costs -- and |FLASHDISCS asked one per character of
;; every label, which is why the list crawled. A getter that has run to its
;; trailing zero leaves nothing behind, so back-to-back questions within one
;; line need no drain; each line still starts with one.
fd_ask:
    call fd_drain
fd_ask_nd:
    push de
    ld a,#D0 : call send
    pop de : push de
    ld a,e   : or #80 : call send
    pop de : push de
    ld a,d   : call getter
    pop de
    ret

;; Is the card answering flash disc questions at all? Carry set if so; if
;; not, says so and clears carry, and the command returns at once.
;;
;; A getter that never started answers 255, and no flash disc question can:
;; the card reserves it. In MIDI mode -- left on by the tracker, say, and the
;; card keeps its mode through a CPC reset -- every byte goes out of the MIDI
;; port and every question gets 255. |ERASEFLASHDISC took that for a slot,
;; then for a label 255 characters long, and printed a screenful of arrows a
;; slow question at a time; |LOADFLASHDISC called it "no library". The job
;; status is the cheapest question there is, and it is answered 0 to 10.
fd_alive:
    push de
    ld e,0 : ld d,0 : call fd_ask
    pop de
    cp 255
    jr z,fd_mute
    cp 8                        ; FD_NOLIB: the library is off -- the 664/6128
    scf                         ; build, where the machine's own drive is the
    ret nz                      ; drive. Before this, |FLASHDISCS listed 54 free
    ld hl,msg_fd_nolib          ; slots and a disc "in the drive" anyway.
    jr fd_dead
fd_mute:
    ld hl,msg_fd_mute
fd_dead:
    call puts
    or a
    ret

msg_fd_mute:    db "The card is not answering.",13,10
                db "In MIDI mode? |MIDIOFF first.",13,10
                db "In DK mode? |SSA1 first.",13,10,0
msg_fd_nolib:   db "No flash discs in this firmware.",13,10
                db "The 664/6128 build leaves them off:",13,10
                db "the machine's own drive is the drive.",13,10,0

r_loadfd:
    ld c,1 : call needc
    ld d,(ix+0)
    ld e,1
    jr fd_go
r_savefd:
    ld c,1 : call needc
    ld d,(ix+0)
    ld e,2
    jr fd_go
r_flashdisc:
    ld c,0 : call needc
    ld d,0                      ; 0: the slot it came from
    ld e,2

;; A SAVE IS STARTED, NOT WAITED FOR. The card must not erase while the CPC
;; is running code out of one of its ROMs -- 48 erases with this very RSX
;; waiting in its loop, fetched from the card, garbled the screen and froze
;; the machine twice, where the same 48 with the CPC at BASIC's prompt did
;; nothing at all. So a save hands over and returns to BASIC, which runs from
;; the CPC's own ROM, and the card does its work there. |FLASHDISCS says how
;; far it has got; any card command meanwhile just pauses it.
;;
;; A plain load IS waited for: it writes no flash, only copies flash into the
;; drive. One that must first write the changed disc back is a save, and the
;; card says so (10) rather than have this sit on it.
fd_go:
    call fd_alive
    ret nc
    call fd_ask
    cp 10
    jr z,fd_wb
    or a
    jp nz,fd_err
    ld a,e
    cp 1
    jr z,fd_waitload
    ld hl,msg_fd_saving         ; "Saving to flash disc n ..."
    call puts
    ld a,d
    or a
    jr nz,fd_saving_n
    ld e,7 : ld d,0             ; |FLASHDISC: the slot it is going back to
    call fd_ask
    ld d,a
fd_saving_n:
    ld a,d
    call putdec
    ld hl,msg_fd_bg
    jp puts
fd_wb:
    ld hl,msg_fd_wb
    jp puts

fd_waitload:
    ld b,0                      ; consecutive polls with no answer
    ld h,#FF                    ; the last answer, to confirm a final one
fd_wait:
    push hl
    push bc
    push de
    call MC_WAIT_FLYBACK
    call fd_drain
    ld a,#D0 : call send
    ld a,#80 : call send
    xor a    : call getter
    pop de
    pop bc
    pop hl
    cp 10                       ; 0-9 is a status; anything else is noise
    jr c,fd_answered
    djnz fd_wait                ; 256 polls, five seconds, without one
    ld hl,msg_fd_gone
    jp puts
fd_answered:
    ld b,0
    cp 1
    jr z,fd_busy
    cp h                        ; final -- but only if the last poll agreed
    ld h,a
    jr nz,fd_wait
    or a
    jp nz,fd_err
    ld hl,msg_fd_loaded
    call puts
    ld a,d
    call putdec
    ld hl,msg_fd_indrive
    jp puts
fd_busy:
    ld h,a
    jr fd_wait

;; A = the reason, 2 to 9. Anything else is a card that is not this one.
fd_err:
    push af
    ld hl,msg_fd
    call puts
    pop af
    cp 10
    jr c,fd_err_known
    ld a,8
fd_err_known:
    add a,a
    ld e,a
    ld d,0
    ld hl,fd_reasons
    add hl,de
    ld a,(hl)
    inc hl
    ld h,(hl)
    ld l,a
    call puts
    jp crlf

fd_reasons:
    dw fdr_ok, fdr_busy, fdr_empty, fdr_badslot, fdr_nodisc
    dw fdr_nohome, fdr_damaged, fdr_noroom, fdr_nolib, fdr_toobig
fdr_ok:      db "done",0
fdr_busy:    db "still busy with the last one",0
fdr_empty:   db "that slot is empty",0
fdr_badslot: db "no such slot (1-54)",0
fdr_nodisc:  db "the drive is empty",0
fdr_nohome:  db "this disc is from the PC; use |SAVEFLASHDISC,n",0
fdr_damaged: db "that slot is damaged",0
fdr_noroom:  db "no room there",0
fdr_nolib:   db "this card has no flash discs",0
fdr_toobig:  db "too big for the drive",0

msg_fd:         db "Flash disc: ",0
msg_fd_gone:    db "Flash disc: the card stopped answering.",13,10,0
msg_fd_loaded:  db "Flash disc ",0
msg_fd_saving:  db "Saving to flash disc ",0
msg_fd_bg:      db " in the background;",13,10
                db "|FLASHDISCS says when it is done.",13,10,0
msg_fd_wb:      db "The disc in the drive has changed, so it",13,10
                db "goes back to its slot first. The drive",13,10
                db "is empty until the new disc is in;",13,10
                db "|FLASHDISCS says when.",13,10,0
msg_fd_indrive: db " is in the drive.",13,10,0

;; |ERASEFLASHDISC,n -- delete flash disc n. A disc using several slots goes
;; as a whole: the card erases the slot's header, and the slots after it were
;; only ever "part of" it.
;;
;; It asks first, with the slot and its label -- a flash disc can hold the
;; only copy of something the CPC saved -- and waits in KM WAIT CHAR, which
;; runs in the CPC's own ROM, so nothing is fetched from this card meanwhile.
;; Only Y erases. An empty slot, or one inside a bigger disc, is refused
;; before the question.
;;
;; Started, not waited for, for the same reason as a save: it is a flash
;; erase, so the card makes it once the CPC is back in BASIC. The drive is not
;; touched. If it holds this very disc, the disc stays in it and simply has no
;; slot any more -- |SAVEFLASHDISC,n gives it a new one.
r_erasefd:
    ld c,1 : call needc
    call fd_alive
    ret nc
    ld d,(ix+0)
    ld e,3 : call fd_ask        ; 0 free, 254 inside another disc, k = its slots
    or a
    jr nz,fde_some
    ld a,2 : jp fd_err          ; "that slot is empty"
fde_some:
    cp 254
    jr nz,fde_ask
    ld a,3 : jp fd_err          ; "no such slot": inside a bigger disc
fde_ask:
    ld hl,msg_fd_eraseq
    call puts
    push de
    ld a,d : call putdec
    ld a,#3A : call TXT_OUTPUT  ; ':'
    ld a,#20 : call TXT_OUTPUT
    pop de
    push de                     ; the slot, kept for the erase
    ld e,5 : call fd_ask        ; the label's length, then its characters
    ld b,a
    or a
    jr z,fde_q
fde_ch:
    push bc
    ld e,6 : ld d,0 : call fd_ask
    call TXT_OUTPUT
    pop bc
    djnz fde_ch
fde_q:
    ld hl,msg_fd_yn
    call puts
    call KM_WAIT_CHAR
    call TXT_OUTPUT             ; echo the key
    push af
    call crlf
    pop af
    pop de
    and #DF                     ; y -> Y
    cp #59                      ; 'Y'
    jr z,fde_go
    ld hl,msg_fd_kept
    jp puts
fde_go:
    ld e,4 : call fd_ask
    or a
    jp nz,fd_err
    ld hl,msg_fd_ebg
    jp puts

msg_fd_eraseq:  db "Erase flash disc ",0
msg_fd_yn:      db "? (Y/N) ",0
msg_fd_kept:    db "Not erased.",13,10,0
msg_fd_ebg:     db "Erasing it in the background;",13,10
                db "|FLASHDISCS says when it is done.",13,10,0

;; ---------------------------------------------------------------- DSKCOPY
;; |DSKCOPY  the disc in the card's drive onto a real disc in drive A, track
;;           by track and in any format: each track's ids and sectors are read
;;           from the card's drive, and drive A gets the track formatted with
;;           the same ids, written, and read back against the copy.
;;
;; The engine is disk/asm/dskcopy_core.inc, the very code DSKCOPY.BAS pokes
;; in. It keeps its variables beside its code, so it cannot run from ROM: it
;; is assembled for &4000, kept here, and copied there first. It uses RAM
;; &4000-&57FF, so a BASIC program in memory may be lost -- the question
;; says so. The card's drive must be the Vortex one at &FBF6 (always, on the
;; 664/6128 firmware; VX on the 464's), and drive A belongs to the machine's
;; own controller at &FB7E: a 664 or 6128's own drive, or a 464's real DDI-1.
;; The engine checks both are there before it waits on either.

DK_ENGINE equ #4000

r_dskcopy:
    or a
    ld hl,msg_args
    jp nz,puts                  ; it takes no parameters
    ld hl,msg_dk_intro
    call puts
    call KM_WAIT_CHAR
    call TXT_OUTPUT             ; echo the key
    push af
    call crlf
    pop af
    and #DF                     ; y -> Y
    cp #59                      ; 'Y'
    ld hl,msg_dk_no
    jp nz,puts

    ld hl,dk_image              ; the engine, into RAM
    ld de,DK_ENGINE
    ld bc,dk_image_end-dk_image
    ldir

    ld b,0                      ; B = the track
dk_loop:
    push bc
    ld hl,msg_dk_track
    call puts
    pop bc
    push bc
    ld a,b
    call putdec
    pop bc
    push bc
    ld l,b                      ; the engine's one parameter, the track,
    ld h,0                      ; as BASIC would pass it: IX points at it
    push hl
    ld ix,0
    add ix,sp
    ld a,1
    call DK_ENGINE
    pop hl
    pop bc
    ld a,(dc_status)
    cp 1
    jr z,dk_end                 ; no such track: the end of the disc
    or a
    jr nz,dk_fail
    push bc
    ld hl,msg_dk_dash
    call puts
    ld a,(dc_count)
    call putdec
    ld hl,msg_dk_from
    call puts
    ld a,(dc_firstr)
    call puthex2
    ld hl,msg_dk_ok
    call puts
    call KM_READ_CHAR           ; ESC between tracks stops it
    pop bc
    jr nc,dk_next
    cp #FC
    jr z,dk_esc
dk_next:
    inc b
    ld a,b
    cp 42                       ; tracks 0-41 at most
    jr c,dk_loop

dk_end:
    call dk_motoroff
    ld a,b
    or a
    ld hl,msg_dk_empty
    jp z,puts
    ld hl,msg_dk_done1
    call puts
    ld a,b
    call putdec
    ld hl,msg_dk_done2
    jp puts

dk_esc:
    call dk_motoroff
    ld hl,msg_dk_esc
    jp puts

dk_fail:
    push af
    call dk_motoroff
    call crlf
    ld hl,msg_dk_stopped
    call puts
    pop af
    ld hl,msg_dk_why            ; status 2 is the first in the list
    sub 2
    jr z,dk_said
    ld b,a
dk_skip:
    ld a,(hl)
    inc hl
    or a
    jr nz,dk_skip
    djnz dk_skip
dk_said:
    call puts
    ld a,(dc_status)
    cp 9                        ; 9-11: nothing was read or written, so a
    jp nc,crlf                  ; sector and a result would say nothing
    ld hl,msg_dk_sector
    call puts
    ld a,(dc_badr)
    call puthex2
    ld hl,msg_dk_result
    call puts
    ld hl,dc_rbuf
    ld b,7
dk_res:
    ld a,' '
    call TXT_OUTPUT
    ld a,(hl)
    push hl
    push bc
    call puthex2
    pop bc
    pop hl
    inc hl
    djnz dk_res
    jp crlf

dk_motoroff:
    push bc
    ld bc,#FA7E
    xor a
    out (c),a
    pop bc
    ret

;; A as two hex digits.
puthex2:
    push af
    rrca
    rrca
    rrca
    rrca
    call ph_nib
    pop af
ph_nib:
    and #0F
    add a,'0'
    cp '9'+1
    jr c,ph_out
    add a,7
ph_out:
    jp TXT_OUTPUT

msg_dk_intro:                   ; 39 columns at most: a 464 starts in MODE 1
    db "DSKCOPY: the disc in the card's drive",13,10
    db "onto the disc in drive A, track by",13,10
    db "track, in any format. Each track is",13,10
    db "formatted, written and read back.",13,10
    db "ANYTHING ON THE DISC IN DRIVE A IS",13,10
    db "LOST, and RAM &4000-&57FF is used: a",13,10
    db "BASIC program in memory may go too.",13,10
    db "Copy now? (Y/N) ",0
msg_dk_no:      db "Nothing written.",13,10,0
msg_dk_track:   db "Track ",0
msg_dk_dash:    db ": ",0
msg_dk_from:    db " sectors from &",0
msg_dk_ok:      db ", ok",13,10,0
msg_dk_empty:   db ": the card's drive is empty",13,10,0
msg_dk_done1:   db ": the end of the disc",13,10,0
msg_dk_done2:   db " tracks copied, all read back.",13,10,0
msg_dk_esc:     db 13,10,"Stopped by ESC.",13,10,0
msg_dk_stopped: db "Stopped:",13,10,0
msg_dk_sector:  db 13,10,"sector &",0
msg_dk_result:  db ", result",0
msg_dk_why:
    db "a track this cannot copy (over 9",13,10,"sectors, or not 512 bytes)",0      ; 2
    db "a read error on the card's drive",0                                  ; 3
    db "the disc in drive A is write-protected",0                            ; 4
    db "formatting failed",0                                                 ; 5
    db "writing failed",0                                                    ; 6
    db "the read-back did not match",0                                       ; 7
    db "drive A is not ready (no disc?)",0                                   ; 8
    db "a bad call",0                                                        ; 9
    db "no disc controller for drive A at &FB7E",0                           ; 10
    db "the card's drive is not at &FBF6:",13,10,"VX on its USB console, or GO is off",0  ; 11

;; The engine, assembled for &4000 and kept here until it is copied there.
dk_image:
    org #4000,$
    include "../disk/asm/dskcopy_core.inc"
    org $$
dk_image_end:

;; ------------------------------------------------------- the drive's ports
;; |VORTEX[,slot]  the Vortex world: the card's drive at &FBF6/&FBF7, as a
;;                 Vortex F1-S/D controller, and the DOS in `slot` -- a VDOS
;;                 that looks there -- as ROM 7
;; |DDI1[,slot]    the DDI-1 world: the drive at &FB7E/&FB7F, and the DOS in
;;                 `slot` -- AMSDOS, Parados -- as ROM 7. With NO real DDI-1
;;                 fitted, or both drive the data bus
;;
;; Then the CPC resets into it. The slot is remembered, so it is named once.
;; On a 664/6128 build the machine's AMSDOS keeps ROM 7 and &FB7E: |VORTEX
;; gives the slot a free number below 7, and |DDI1 is refused.
;;
;;   &D0 &8C n   n = pair (0 DDI-1, 1 Vortex) | &80 + slot<<4 if a slot is
;;               named; 2 just asks. Answered as a getter: &80|slot<<4|pair
;;               when done, else &40 no slot known, &41 not on a 664/6128,
;;               &42 no ROM in that slot, &43 no free ROM number.
;;
;; The port and the DOS move TOGETHER because a DOS whose controller is not
;; where it looks crashes at its next disc access and at every boot after:
;; the first |DDI1 moved only the port, VDOS (patched to &FBF6) was still
;; ROM 7, and the 464 would not start until the console moved the drive back.
;;
;; The reset runs from RAM, interrupts off, after waiting a second and a
;; half: the card saves the new ROM map and drive to flash once the CPC has
;; left it alone for a quarter of a second, and a CPC fetching this ROM or
;; resetting through the ROM walk is exactly what that must not overlap.
r_vortex:
    ld d,1
    jr fdp_args
r_ddi1:
    ld d,0
fdp_args:
    or a                        ; A = the number of parameters
    jr z,fdp_set
    dec a
    ld hl,msg_args
    jr nz,fdp_say               ; more than one
    ld a,(ix+1)
    or a
    jr nz,fdp_badslot
    ld a,(ix+0)
    cp 8
    jr nc,fdp_badslot
    rlca : rlca : rlca : rlca   ; the slot, in bits 4-6
    or #80
    or d
    ld d,a
fdp_set:
    ld e,12 : call fd_ask       ; A = the card's answer
    cp 255
    ld hl,msg_fd_mute
    jr z,fdp_say
    bit 7,a
    jr nz,fdp_done
    ld hl,msg_fdp_noslot
    cp #40
    jr z,fdp_say
    ld hl,msg_fdp_664
    cp #41
    jr z,fdp_say
    ld hl,msg_fdp_empty
    cp #42
    jr z,fdp_say
    ld hl,msg_fdp_nonum
    cp #43
    jr z,fdp_say
    ld hl,msg_fdp_old           ; firmware from before the switch
fdp_say:
    jp puts
fdp_badslot:
    ld hl,msg_fdp_slots
    jp puts

fdp_done:
    push af
    ld hl,msg_fdp_ddi1
    bit 0,a
    jr z,fdp_which
    ld hl,msg_fdp_vortex
fdp_which:
    call puts
    pop af
    rrca : rrca : rrca : rrca
    and 7
    add a,"0"
    call TXT_OUTPUT
    ld hl,msg_fdp_reset
    call puts
    ld hl,-(fdp_stub_end-fdp_stub)
    add hl,sp
    ld sp,hl                    ; room on the stack, which the stub never uses
    ex de,hl
    ld hl,fdp_stub
    ld bc,fdp_stub_end-fdp_stub
    ldir
    ld hl,0
    add hl,sp
    jp (hl)

;; Copied to RAM and run there: about 1.4 s with interrupts off -- nothing
;; fetched from the card, no ticker calling into a ROM -- then the reset the
;; firmware itself starts with: lower ROM in, upper ROM out, mode 1, to 0.
fdp_stub:
    di
    ld d,3
fdp_outer:
    ld bc,0
fdp_inner:
    dec bc
    ld a,b
    or c
    jr nz,fdp_inner
    dec d
    jr nz,fdp_outer
    ld bc,#7F89
    out (c),c
    jp 0
fdp_stub_end:

msg_fdp_vortex: db "Vortex: drive at &FBF6, DOS in slot ",0
msg_fdp_ddi1:   db "DDI-1: drive at &FB7E, DOS in slot ",0
msg_fdp_reset:  db 13,10,"Resetting...",13,10,0
msg_fdp_noslot: db "Which slot holds that DOS? Name it",13,10
                db "once: |VORTEX,slot or |DDI1,slot",13,10,0
msg_fdp_664:    db "Not on a 664/6128: &FB7E is the",13,10
                db "machine's own drive.",13,10,0
msg_fdp_empty:  db "No ROM in that slot.",13,10,0
msg_fdp_nonum:  db "No ROM number 1-6 free for it.",13,10,0
msg_fdp_slots:  db "Slots are 0-7.",13,10,0
msg_fdp_old:    db "This firmware has no |VORTEX.",13,10,0

;; |FLASHDISCS -- the list. One getter per slot to ask what is there, then the
;; label a character at a time; about a second for a full library.
;;
;; Thirty discs is more than a screen, so it pages: SPACE held holds the list,
;; ESC stops it, and a full window waits for SPACE. Like r_spscreen, the page
;; state lives in bytes carved off the stack, SP lowered first:
;;   +0 the row this page began on  +1 the roll count then  +2 lines a page
;;   +3 ESC seen: a line takes a quarter of a second, the label being read a
;;      character at a time, and a tap of ESC fitted between two looks at the
;;      key in MAME. So it is looked at after every character, and remembered.
r_flashdiscs:
    ld c,0 : call needc
    call fd_alive
    ret nc
    push iy
    ld hl,-4
    add hl,sp
    ld sp,hl
    push hl
    pop iy
    call fds_mark
    push iy
    call TXT_GET_WINDOW         ; L = top row, E = bottom row
    pop iy
    ld a,e
    sub l                       ; the height less one: room for the prompt
    jr nz,fds_tall
    inc a                       ; a one-row window still has to move on
fds_tall:
    ld (iy+2),a
    ld (iy+3),0
    ld e,9 : ld d,0 : call fd_ask       ; a job running?
    or a
    jr z,fds_drive
    cp 4
    jr nc,fds_drive                     ; not an answer: say nothing
    push af
    ld hl,msg_fds_busy
    call puts
    pop af
    ld hl,msg_fds_saving
    cp 1
    jr z,fds_what
    ld hl,msg_fds_loading
    cp 2
    jr z,fds_what
    ld hl,msg_fds_erasing
fds_what:
    call puts
    ld e,10 : ld d,0 : call fd_ask      ; which slot
    call putdec
    ld a,',' : call TXT_OUTPUT
    ld a,' ' : call TXT_OUTPUT
    ld e,11 : ld d,0 : call fd_ask      ; how far
    call putdec
    ld hl,msg_fds_pct
    call puts
fds_drive:
    ld hl,msg_fds_drive
    call puts
    ld e,7 : ld d,0 : call fd_ask       ; the drive's slot; 0 if it holds none
    or a
    jr z,fds_nohome
    cp 255
    jr z,fds_nohome
    push af
    ld hl,msg_fds_fd
    call puts
    pop af
    call putdec
    ld e,8 : ld d,0 : call fd_ask       ; changed?
    or a
    jr z,fds_head
    ld hl,msg_fds_changed
    call puts
    jr fds_head
fds_nohome:
    ld hl,msg_fds_none
    call puts
fds_head:
    call crlf
    ld d,1                      ; the slot
    ld b,0                      ; free slots, counted
fds_slot:
    push bc
    push de
    ld e,3 : call fd_ask        ; 0 free, 254 inside another disc, k = k slots
    pop de
    pop bc
    or a
    jr nz,fds_used
    inc b
    jr fds_next
fds_used:
    cp 254
    jr z,fds_next
    push bc
    push de
    push af
    ld a,d : call putdec
    pop af
    pop de
    push de
    cp 2
    jr c,fds_one
    push af                     ; a disc using several slots says how many
    ld hl,msg_fds_open
    call puts
    pop af
    call putdec
    ld hl,msg_fds_slots
    call puts
    jr fds_label
fds_one:
    ld a,' ' : call TXT_OUTPUT
    ld a,' ' : call TXT_OUTPUT
fds_label:
    pop de
    push de
    ld e,5 : call fd_ask_nd     ; the label's length; then its characters
    pop de
    push de
    ld b,a
    or a
    jr z,fds_eol
fds_ch:
    push bc
    ld e,6 : ld d,0 : call fd_ask_nd
    call TXT_OUTPUT
    call fds_esc
    pop bc
    djnz fds_ch
fds_eol:
    call crlf
    pop de
    pop bc
    call fds_more
    jr c,fds_out                ; ESC
fds_next:
    inc d
    ld a,d
    cp 55
    jr c,fds_slot
    ld a,b : call putdec
    ld hl,msg_fds_free
    call puts
    ;;  ESC also kicked BASIC's break event, from the firmware's own key scan.
    ;;  At the Ready prompt BASIC drops it; in a program it pauses, as for any
    ;;  ESC -- ESC again is Break, any other key carries on (MAME, 464 and
    ;;  6128). Wait for the key to be let go, or that pause would see it still
    ;;  down. Then empty the key buffer: SPACE held went in there too, and
    ;;  would turn up at the Ready prompt.
fds_out:
    call waitframe
    ld a,66 : call KM_TEST_KEY  ; ESC
    jr nz,fds_out
fds_drain:
    call KM_READ_CHAR
    jr c,fds_drain
    ld hl,4
    add hl,sp
    ld sp,hl
    pop iy
    ret

;; After each line. Carry set: ESC, stop. The keys come from KM TEST KEY --
;; the key map the firmware's scan keeps, not the key buffer.
fds_more:
    push bc
    push de
fdm_hold:
    call fds_esc
    ld a,(iy+3)
    or a
    scf
    jr nz,fdm_done              ; ESC, now or during the line
    ld a,47 : call KM_TEST_KEY  ; SPACE: held, the list waits
    jr z,fdm_page
    call waitframe
    jr fdm_hold
fdm_page:
    ;;  Lines since the page began: the rows the cursor moved down, plus the
    ;;  times the window scrolled -- which TXT GET CURSOR counts in A, one
    ;;  down for each scroll up. That way a label too long for the row,
    ;;  which wraps, counts as the two lines it takes.
    push iy
    call TXT_GET_CURSOR         ; L = row, A = roll count
    pop iy
    ld h,a
    ld a,(iy+1)
    sub h                       ; scrolls since
    add a,l
    sub (iy+0)                  ; plus rows moved
    cp (iy+2)
    ccf
    jr nc,fdm_done              ; not full yet; carry clear, go on
    ld hl,msg_fds_more
    call puts
fdm_wait:
    call waitframe
    ld a,66 : call KM_TEST_KEY  ; ESC
    scf
    jr nz,fdm_clear
    ld a,47 : call KM_TEST_KEY  ; SPACE
    jr z,fdm_wait
    or a                        ; carry clear: the next page
fdm_clear:
    push af
    ld a,13 : call TXT_OUTPUT
    ld a,18 : call TXT_OUTPUT   ; clear to the end of the line: the prompt off
    call fds_mark               ; and the next page starts on this row
    pop af
fdm_done:
    pop de
    pop bc
    ret

;; ESC down: remember it. Keeps BC and DE, which the label loop needs.
fds_esc:
    push bc
    push de
    ld a,66 : call KM_TEST_KEY
    jr z,fde_up
    ld (iy+3),1
fde_up:
    pop de
    pop bc
    ret

;; Where a page begins: this row, and the roll count now.
fds_mark:
    push iy
    call TXT_GET_CURSOR
    pop iy
    ld (iy+0),l
    ld (iy+1),a
    ret

msg_fds_busy:    db "Busy: ",0
msg_fds_saving:  db "saving flash disc ",0
msg_fds_loading: db "loading flash disc ",0
msg_fds_erasing: db "erasing flash disc ",0
msg_fds_pct:     db "% done",13,10,0
msg_fds_drive:   db "In the drive: ",0
msg_fds_fd:      db "flash disc ",0
msg_fds_none:    db "no flash disc",0       ; empty, or a disc from the PC
msg_fds_changed: db " (changed)",0
msg_fds_open:    db " (",0
msg_fds_slots:   db " slots) ",0
msg_fds_free:    db " of 54 slots free.",13,10,0
msg_fds_more:    db "SPACE=more ESC=stop",0  ; 19: fits MODE 0's twenty


;; --------------------------------------------------------------- big clock
;; |BIGCLOCK -- the time in Michael's own 1987 digits, until a key is pressed.
;;
;; The font is his, lifted from ZAHLEN.BAS on mwsoft1.dsk: "Zahlen fuer die
;; Interrupt-Uhr, (C) 1987 by Michael Wessel. MW-Soft 20.10.1987". It POKEd
;; 770 bytes to &9CF0 and saved them as zahlen.bin for its DIGI-UHR.BAS to
;; load -- and 11 glyphs of 10 rows of 7 is exactly 770, so the file was the
;; table in bigfont.inc, generated from its DATA rather than retyped.
;;
;; Not TFM's |BIGWATCH, deliberately: lifting that would be the same licence
;; problem this repository already refuses for Amstrad 1985 driver. This one
;; is Michael's own code, 39 years on, reading a clock it never had.
;;
;; MODE 2, because eight glyphs seven wide want 80 columns. Nothing is stored
;; in RAM -- a ROM has none of its own -- so the only state is the previous
;; seconds, carried in B and saved around every firmware call.

r_bigclock:
    ld a,2
    call SCR_SET_MODE
    call TXT_CLEAR_WINDOW
    ld b,255                    ; a value no second can be, so the first
bclk_loop:                      ; pass always draws
    push bc
    ld a,#D5
    call getter
    pop bc
    cp b
    jr z,bclk_key
    ld b,a
    push bc
    ld a,#D3 : call getter : ld c,CLKCOL      : call bclk_pair
    ld a,10  :               ld c,CLKCOL+16   : call bclk_glyph
    ld a,#D4 : call getter : ld c,CLKCOL+24   : call bclk_pair
    ld a,10  :               ld c,CLKCOL+40   : call bclk_glyph
    ld a,#D5 : call getter : ld c,CLKCOL+48   : call bclk_pair
    call bclk_extra
    pop bc
bclk_key:
    push bc
    call KM_READ_CHAR
    pop bc
    jr nc,bclk_loop
    cp 'q'
    jr z,bclk_done
    cp 'Q'
    jr z,bclk_done
    cp ' '
    jr nz,bclk_loop
    ;; SPACE: say the time, the date and the temperature. The card buffers
    ;; DECtalk lines, so the three queue rather than talking over each other.
    push bc
    ld a,#DD : call send
    ld a,#DC : call send
    ld a,#D1 : call send
    pop bc
    jr bclk_loop
bclk_done:
    ld a,2
    call SCR_SET_MODE
    jp TXT_CLEAR_WINDOW

;; The date, the temperature and the two keys, under the digits.
bclk_extra:
    ld h,33 : ld l,19      ; "20yy-mm-dd  Ddd" is 15 wide
    call TXT_SET_CURSOR
    ld a,#D6 : call getter      ; year
    push af
    ld hl,msg_20
    call puts
    pop af
    call putdec2
    ld a,'-'
    call TXT_OUTPUT
    ld a,#D7 : call getter      ; month
    call putdec2
    ld a,'-'
    call TXT_OUTPUT
    ld a,#D8 : call getter      ; date
    call putdec2
    ld a,' '
    call TXT_OUTPUT
    ld a,' '
    call TXT_OUTPUT
    ld a,#D9 : call getter      ; weekday, 1 = Monday
    and 7
    jr z,bclk_temp
    dec a
    add a,a
    add a,a                     ; four bytes an entry
    ld hl,daynames
    ld e,a
    ld d,0
    add hl,de
    call puts
bclk_temp:
    ld h,35 : ld l,21      ; "nn degrees C" is 12
    call TXT_SET_CURSOR
    ld a,#D2 : call getter
    call putdec2
    ld hl,msg_degc
    call puts
    ld h,14 : ld l,24      ; the key line is 54
    call TXT_SET_CURSOR
    ld hl,msg_keys
    jp puts

;; A = 0..99, printed as two digits.
putdec2:
    ld b,0
putdec_t:
    cp 10
    jr c,putdec_d
    sub 10
    inc b
    jr putdec_t
putdec_d:
    push af
    ld a,b
    add a,'0'
    push bc
    call TXT_OUTPUT
    pop bc
    pop af
    add a,'0'
    jp TXT_OUTPUT

msg_20:    db "20",0
msg_degc:  db " degrees C",0
msg_keys:  db "SPACE speaks the time, date and temp.  Q quits.",0
daynames:  db "Mon",0,"Tue",0,"Wed",0,"Thu",0,"Fri",0,"Sat",0,"Sun",0

;; A = 0..99, C = the column of its first digit.
bclk_pair:
    ld b,0
bclk_tens:
    cp 10
    jr c,bclk_tens_done
    sub 10
    inc b
    jr bclk_tens
bclk_tens_done:
    ;; B = tens, A = units, C = the column.
    ;;
    ;; The column has to come off the STACK after drawing the tens, not out
    ;; of a register: bclk_glyph uses E for its row counter, so an earlier
    ;; version that stashed the column there read it back as 10 and drew
    ;; every units digit on top of column 10. Only the first digit ever
    ;; looked right.
    push af                     ; the units digit
    push bc                     ; and the column
    ld a,b
    call bclk_glyph             ; tens, where we were told
    pop bc                      ; C = the column again
    ld a,c
    add a,BIGW+1
    ld c,a                      ; one glyph to the right
    pop af                      ; the units digit
    jp bclk_glyph

;; A = a glyph 0..10, C = its column. IX walks the glyph; the firmware is not
;; asked to preserve anything, so everything is pushed around its calls.
bclk_glyph:
    push bc
    ld hl,bigfont
    ld de,BIGW*BIGH
    or a
    jr z,bclk_ready
    ld b,a
bclk_mul:
    add hl,de
    dec b
    jr nz,bclk_mul
bclk_ready:
    pop bc
    push ix
    push hl
    pop ix                      ; IX = this glyph
    ld e,0                      ; the row
bclk_row:
    push de
    push bc
    ld h,c
    ld a,CLKROW
    add a,e
    ld l,a
    call TXT_SET_CURSOR
    pop bc
    pop de
    ld b,BIGW
bclk_chr:
    ld a,(ix+0)
    inc ix
    push bc
    push de
    call TXT_OUTPUT
    pop de
    pop bc
    dec b
    jr nz,bclk_chr
    inc e
    ld a,e
    cp BIGH
    jr nz,bclk_row
    pop ix
    ret

;; ------------------------------------------------------------------ LSINFO

r_lsinfo:
    call page                   ; both of these are wide and long
    ld hl,infotext
    jp puts

infotext:
    db "LambdaSpeak AI -- firmware 4.0, ROM 1.0",13,10
    db "&C9 reports 100.",13,10,13,10
    db "Hardware and firmware: Michael Wessel.",13,10
    db "The big digits are his, from the 1987",13,10
    db "MW-Soft Interrupt-Uhr.",13,10,13,10
    db "LambdaSpeak 3, and the protocol this",13,10
    db "card answers: TFM / Tolkin.",13,10,13,10
    db "This ROM and much of the firmware were",13,10
    db "written with Claude (Anthropic).",13,10,13,10
    db "GPL-3. |LSAIHELP lists the commands.",13,10,0

;; -------------------------------------------------------------------- card

;; |RESET -- back to the power-up mode, and NOT a &FF.
;;
;; A real &FF could not be issued from this ROM at first. ls4_proto_reset()
;; ended with ld_rom_select(ROM_NUM_NONE), so the card stopped serving the
;; very ROM the Z80 was executing from, and the next instruction fetch got
;; nothing. After that the card would not answer for that ROM number again
;; until the CPC's next boot ROM walk, so there was nowhere safe to return to
;; either. That is what made |RESET behave differently every time: garbage, a
;; crash a moment later, or a BASIC error like "Operand missing" when the
;; corruption landed in BASIC's state rather than in the code. The firmware
;; no longer deselects on &FF (2026-11-05), which is what lets |MIDIOFF send
;; one.
;;
;; |RESET sends &E2 instead -- the authentic SSA-1, which is the card's power-up mode
;; -- which is what anyone typing |RESET actually wants: put it back how it
;; started. It resets the mode, the text buffer and the allophone buffer,
;; because entering a mode does all three. It does not touch the ROM slots,
;; the sample store or the settings.
;;
;; The one thing it cannot do is escape serial mode, where &E2 is just a byte
;; to send on. The way out is &FF 20, and |MIDIOFF is the command for that,
;; as it says below.
r_reset:
    ld a,#E2
    call send
    ld hl,msg_reset
    jp puts

msg_reset:
    db "Back to SSA-1 SP0, the power-up mode.",13,10
    db "In serial mode use |MIDIOFF first.",13,10,0

r_led:
    ld c,1
    call needc
    ld a,#F0 : call send
    ld a,(ix+0) : jp send

;; |BUSLED,n -- the card's two bus activity LEDs. 0 off, anything else on.
;;
;; D4 and D5 blink on every bus cycle the card matches, and a running CPC
;; matches constantly, so they flicker the whole time the machine is on. Handy
;; while bringing the bus up, a distraction on video. |RESET does not bring
;; them back -- only a power cycle does -- which is deliberate: see cpc_bus.c.
r_busled:
    ld c,1
    call needc
    ld a,#45 : call extx        ; &D0 &45, then 0 off or anything else on
    ld a,(ix+0) : jp send

r_echo:
    ld a,#C4
    jp send

;; |LSAIHELP / |LSHELP -- and it has to be paged.
;;
;; 62 commands is far more rows of text than MODE 2's twenty-five, so the
;; top scrolled away before anyone could read it. The text carries a 1 where a
;; page ends; `putspage` stops there and says so, and this waits for a key in
;; KM WAIT CHAR -- which blocks inside the CPC's own lower ROM, so nothing is
;; fetched from this card while it waits. That routine was equ'd for |SAYK and
;; removed with it; it turns out to have a second use.
r_help:
    ld hl,helptext
hlp_page:
    push hl                     ; `page` sets the mode and clears the window,
    call page                   ; and the firmware promises nothing about HL
    pop hl
    call putspage
    or a
    ret z                       ; that was the last page
    push hl
    ld hl,hlp_more
    call puts
    call KM_WAIT_CHAR
    pop hl
    jr hlp_page

;; Prints until 0 (the end of the text) or 1 (the end of a page). Returns that
;; byte in A, with HL just past it.
;;
;; The old r_help did `call page` and THEN `ld hl,helptext`, which is the right
;; order and was not an accident. Turning it into a loop moved the load above
;; the call, so HL was the text pointer going in and whatever SCR SET MODE and
;; TXT CLEAR WINDOW left behind coming out -- |LSHELP printed from a random
;; address and looped on it. Hence the push.
putspage:
    ld a,(hl)
    inc hl
    cp 2
    ret c                       ; 0 or 1: nothing more on this page
    push hl
    call TXT_OUTPUT
    pop hl
    jr putspage

hlp_more:
    db 13,10,"-- any key for the rest --",0

;; MODE 2 and a clean screen, for the two text pages. SCR SET MODE clears on
;; its own, but calling it when the machine is already in MODE 2 is not a
;; promise either way, so the window is cleared as well.
page:
    ld a,2
    call SCR_SET_MODE
    jp TXT_CLEAR_WINDOW

helptext:
    db "LambdaSpeak AI ROM 1.0",13,10,13,10
    db "speech   |SAY,s  |SPO,s  |PHON,s[,v]  |FLUSH  |STOP",13,10
    db "         |SPSCREEN reads the screen; ,x1,y1,x2,y2 a window",13,10
    db "modes    |DECTALK |SSA1 |DK |EMUSSA1 |EMUDK",13,10
    db "set      |VOLUME,n |VOICE,n |RATE,n |FLUSHDELAY,n",13,10
    db "read     |VERSION,@v% |MODE,@m% |TEMP,@t%",13,10
    db "         (@ needs the variable to exist: v%=0 first;",13,10
    db "          or call them bare and they print)",13,10
    db "clock    |SAYTIME |SAYDATE |SAYTEMP",13,10
    db "         |TIME,@h%,@m%,@s%   |DATE,@y%,@m%,@d%,@w%",13,10
    db "         |TIME and |DATE bare print it; so do the three above",13,10
    db "         |SETTIME,h,m,s      |SETDATE,y,m,d,w",13,10
    db 1                        ; page break: 25 rows is the screen
    db "LambdaSpeak AI ROM 1.0 -- continued",13,10,13,10
    db "mp3      |MP3,n |MP3STOP |MP3PAUSE |MP3NEXT |MP3PREV",13,10
    db "         |MP3VOL,n |SERIAL,baud",13,10
    db "midi     |MIDI  |MIDISER  |MIDIOFF   -- |MIDI first for:",13,10
    db "         |MIDINOTE,chan,note,vel[,frames]    |MIDIPANIC",13,10
    db "         |MIDIPROG,chan,instr    |MIDICC,chan,cc,value",13,10
    db "         |MIDIPIANO,instrument,channel -- the keyboard,",13,10
    db "         out of the MIDI port; f4/f6 pick the instrument",13,10
    db "rhythm   |DRUM,v |DRUMHZ,v |DRUMOLD,c |AMDRUM",13,10
    db "         |HIT,ch,a,b,c  fires one drum",13,10
    db 1                        ; page break: 25 rows is the screen
    db "LambdaSpeak AI ROM 1.0 -- continued",13,10,13,10
    db "pcm      |PCMUP,page,n,addr   |PCMGET,page,n,addr  (that one",13,10
    db "         writes to RAM: MEMORY &3FFF first)",13,10
    db "         |PCMPLAY,page,n,rate  (rate/125; 128 is 16 kHz)",13,10
    db "         |PCMERASE |PCMTEST  (n is at most 127 pages)",13,10
    db "         |PCMDEF,sample,page,pages,rate,root",13,10
    db "         |PIANO,sample  plays it; cursors transpose",13,10
    db "rom      |ROMUP,slot,addr  (not the slot you are running",13,10
    db "         from) |ROMNUM,slot,number",13,10
    db "disc     |LOADFLASHDISC,n |SAVEFLASHDISC,n (1-54)",13,10
    db "         |FLASHDISC saves it back  |FLASHDISCS lists them",13,10
    db "         |ERASEFLASHDISC,n deletes one, and frees its slots",13,10
    db "         |DDI1[,slot] drive at &FB7E, |VORTEX[,slot] at",13,10
    db "         &FBF6 (VDOS): that slot's DOS is ROM 7, then reset",13,10
    db "         |DSKCOPY the card's drive onto a real disc in A",13,10
    db "clock+   |BIGCLOCK   info |LSINFO",13,10
    db "other    |RESET (to power-up mode) |LED,n |LSECHO",13,10
    db "         |BUSLED,n turns the bus activity LEDs off (0) and on",13,10
    db "playcity |PLAYCITY,n  |PCINFO  |PCCLOCK,i  |PCOFF",13,10
    db "         |PCREG,chip,reg,val   |PCNOTE,chip,ch,period,vol",13,10
    db "         |LSAIHELP (or |LSHELP)",13,10,0

    include "bigfont.inc"

;; A ROM that does not fit is worth hearing about at build time.
    assert $-#C000 <= #4000

    defs #4000-($-#C000),#FF    ; a ROM is 16 KB whether it needs to be

    save "../roms/LSAI.ROM",#C000,#4000
