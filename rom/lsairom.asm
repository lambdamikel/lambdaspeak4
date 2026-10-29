;; LambdaSpeak AI -- the card's own CPC expansion ROM.  GPL-3.
;;
;; A background ROM of RSX commands for everything this card actually does,
;; and nothing it does not. That is the whole design brief, and it comes from
;; an evening spent watching TFM's LS3.ROM drive this card: most of it works,
;; but of its 79 commands eleven send bytes we have no case for and four send
;; bytes we implement as something else -- `&E9` is `|CONFON` there and
;; GETSPO here, which puts this card into text-collection mode and eats every
;; command after it. docs/ls3-rom-commands.md has the table.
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
;; Not here, deliberately: `|EPSON` (`&EF` is accepted but behaves exactly
;; like DECtalk -- the Epson control language is not implemented, so an RSX
;; for it would be a lie), and LS3's `|CONFON`/`|CONFOFF`/`|BLOCKON`/
;; `|BLOCKOFF`/`|SPEAKMODE`/`|PCMTEST` command bytes.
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
TXT_GET_CURSOR  equ #BB78       ; H = column, L = row, both 1-based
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

    db "RESE","T"+#80
    db "LE","D"+#80
    db "BUSLE","D"+#80
    db "ECH","O"+#80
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
waitidle:
    ld e,100
wi_loop:
    push de
    call MC_WAIT_FLYBACK        ; twenty milliseconds in the lower ROM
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
    ;;    status 0      -- an emulation mode, whose statuses are 00/40/80.
    ;;                     255 cannot be one, so the sentinel is reliable.
    ;;    anything else -- an SP0256 mode, 3F/7F/BF/FF. 0 cannot be one, so
    ;;                     the reply's LEADING zero is reliable instead.
    ;;  If the reply happens to be ready already, this first read takes its
    ;;  leading zero and the first branch handles it correctly anyway.
    in a,(c)
    or a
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

;; Send the string whose DESCRIPTOR address is at IX+0/IX+1.
;; A descriptor is three bytes: the length, then the address of the text.
sendstr:
    ld l,(ix+0)
    ld h,(ix+1)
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

;; |SPO,"text"  -- &E8: the card's own letter-to-sound, through the SP0256.
r_spo:
    ld c,1
    call needc
    ld a,#E8
    call send
    call sendstr
    ld a,13
    call send
    jp waitidle

;; |PHON,"text" -- &E9: the allophones come back rather than being spoken.
;; Printed, because a BASIC program that wants them can read them with |PHON
;; and INP itself; this is the diagnostic form.
r_phon:
    ld c,1
    call needc
    ld a,#E9
    call send
    call sendstr
    ld a,13
    call send
    ld hl,msg_phon
    jp puts

msg_phon:
    db "Allophones are waiting. Read them",13,10
    db "with INP(&FBEE).",13,10,0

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

;; |MIDI    -- &EA, the Ultimate MIDI Card emulation. 31250 implicitly, both
;;             ports decoded, so MIDI IN reads back as well.
r_midi:
    ld a,#EA
    jp send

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
;; and &FF 20 outside serial mode speaks allophone 20, which is how ALFSER
;; came to say "ehy". Worth one RSX to never think about again.
r_midioff:
    ld a,#FF : call send
    ld a,#20 : jp send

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
;; Channel 255 is NOT offered. On the wire it means "leave the mode", and the
;; card implements that by calling its own reset -- which deselects the ROM
;; this code is running from. Use |RESET instead, which goes back to the
;; power-up mode without pulling the rug out.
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
;; THE FIRMWARE CASE DOES NOT EXIST YET: see docs/ls3-rom-commands.md.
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

;; |ROMUP,slot,addr -- 16 KB from RAM into one of the card's four slots.
;; A CPC reprogramming its own expansion ROM board, with no programmer.
;;
;; NOT the slot you are running from. The card refuses that one and says so,
;; because rewriting it changes the code underneath the program doing the
;; rewriting, and no amount of deferring the flash write makes that safe.
;; With LSAI.ROM in slot 2, |ROMUP,0 / 1 / 3 are the ones that work.
;;
;; The new ROM is live the moment the last byte arrives: the card writes the
;; SRAM image the bus actually reads and commits it to flash afterwards, when
;; nothing is being fetched or spoken.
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
;; A real &FF cannot be issued from this ROM at all. ls4_proto_reset() ends
;; with ld_rom_select(ROM_NUM_NONE), so the card stops serving the very ROM
;; the Z80 is executing from, and the next instruction fetch gets nothing.
;; After that the card will not answer for that ROM number again until the
;; CPC's next boot ROM walk, so there is nowhere safe to return to either.
;; That is what made |RESET behave differently every time: garbage, a crash a
;; moment later, or a BASIC error like "Operand missing" when the corruption
;; landed in BASIC's state rather than in the code.
;;
;; So this sends &E2 -- the authentic SSA-1, which is the card's power-up mode
;; -- which is what anyone typing |RESET actually wants: put it back how it
;; started. It resets the mode, the text buffer and the allophone buffer,
;; because entering a mode does all three. It does not touch the ROM slots,
;; the sample store or the settings.
;;
;; The one thing it cannot do is escape serial mode, because the way out is
;; &FF 20 and a bare &FF outside serial mode is the reset that unplugs us.
;; |MIDIOFF is the command for that, and it says so below.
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
    ld a,#C5 : call send
    ld a,(ix+0) : jp send

r_echo:
    ld a,#C4
    jp send

;; |LSAIHELP / |LSHELP -- and it has to be paged.
;;
;; 57 commands is thirty-one rows of text against MODE 2's twenty-five, so the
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
    db "speech   |SAY,s  |SPO,s  |PHON,s  |FLUSH  |STOP",13,10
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
    db "midi     |MIDI  |MIDISER  |MIDIOFF",13,10
    db "rhythm   |DRUM,v |DRUMHZ,v |DRUMOLD,c |AMDRUM",13,10
    db "         |HIT,ch,a,b,c  fires one drum",13,10
    db "pcm      |PCMUP,page,n,addr   |PCMGET,page,n,addr",13,10
    db "         |PCMPLAY,page,n,rate  (rate/125; 128 is 16 kHz)",13,10
    db "         |PCMERASE |PCMTEST  (n is at most 127 pages)",13,10
    db "         |PCMGET writes to RAM: MEMORY &3FFF first",13,10
    db "         |PCMDEF,sample,page,pages,rate,root",13,10
    db "         |PIANO,sample  plays it from the keyboard;",13,10
    db "         cursor keys transpose by octaves and semitones",13,10
    db "rom      |ROMUP,slot,addr  (not the slot you are running",13,10
    db "         from) |ROMNUM,slot,number",13,10
    db "clock+   |BIGCLOCK   info |LSINFO",13,10
    db "other    |RESET (to power-up mode) |LED,n |ECHO",13,10
    db "         |BUSLED,n turns the bus activity LEDs off (0) and on",13,10
    db "         |LSAIHELP (or |LSHELP)",13,10,0

    include "bigfont.inc"

;; A ROM that does not fit is worth hearing about at build time.
    assert $-#C000 <= #4000

    defs #4000-($-#C000),#FF    ; a ROM is 16 KB whether it needs to be

    save "../roms/LSAI.ROM",#C000,#4000
