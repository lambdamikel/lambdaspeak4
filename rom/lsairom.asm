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
MC_WAIT_FLYBACK equ #BD19       ; returns at the start of the next frame flyback
KM_WAIT_CHAR    equ #BB06       ; blocks in the firmware until a key is pressed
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
    jp r_sayk
    jp r_phon
    jp r_flush
    jp r_stop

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

    jp r_drum
    jp r_drumhz
    jp r_drumold
    jp r_amdrum

    jp r_pcmup
    jp r_pcmplay
    jp r_pcmget
    jp r_pcmerase
    jp r_pcmtest

    jp r_romup
    jp r_romnum

    jp r_reset
    jp r_led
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
    db "SAY","K"+#80
    db "PHO","N"+#80
    db "FLUS","H"+#80
    db "STO","P"+#80

    db "DECTAL","K"+#80
    db "SSA","1"+#80
    db "DKTRONIC","S"+#80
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

    db "DRU","M"+#80
    db "DRUMH","Z"+#80
    db "DRUMOL","D"+#80
    db "AMDRU","M"+#80

    db "PCMU","P"+#80
    db "PCMPLA","Y"+#80
    db "PCMGE","T"+#80
    db "PCMERAS","E"+#80
    db "PCMTES","T"+#80

    db "ROMU","P"+#80
    db "ROMNU","M"+#80

    db "RESE","T"+#80
    db "LE","D"+#80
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
    ld d,0                      ; the previous byte
    ld hl,2000                  ; a bound, not a timing loop
get_poll:
    in a,(c)
    cp 255
    jr z,get_done
    ld d,a
    dec hl
    ld a,h
    or l
    jr nz,get_poll
    ld a,255                    ; no sentinel: say so rather than lie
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
    ;; Three things were tried before this and all of them widened the window
    ;; rather than closing it: pacing the writes, polling READY, and waiting on
    ;; frame flyback. |SAYK, which blocks in the firmware with NO fetches during
    ;; the speech itself, still crashed -- which is what finally pointed at the
    ;; moment of the CR rather than the duration of the speech.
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

;; |SAYK,"text" -- say it, then wait for a key INSIDE the firmware.
;;
;; A test, and a sharp one. |SAY resets the CPC after a few calls because the
;; CPC fetches this ROM from the card while the card is busy speaking, and the
;; flyback wait only reduced the number of exposed fetches -- five to seven a
;; frame -- rather than removing them.
;;
;; KM WAIT CHAR blocks in the CPC's own lower ROM until a key is pressed. One
;; call, no loop, so while the card speaks NOTHING is fetched from it at all.
;; If |SAYK can be used over and over without the CPC dying, the diagnosis is
;; settled: it is the fetches during speech and nothing else.
;;
;; Mike's suggestion. Not a usable |SAY -- it wants a keypress -- but it
;; answers the question a workaround cannot.
r_sayk:
    ld c,1
    call needc
    call sendstr
    ld a,13
    call send
    call KM_WAIT_CHAR           ; the firmware waits; the card is left alone
    ret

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
    db "Allophones are waiting; read them with INP(&FBEE).",13,10,0

r_flush:
    ld a,#DE
    jp send

r_stop:
    ld a,#DF
    jp send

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

;; One getter into one @var%.
onegetter:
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

r_version: ld e,#C9 : jp onegetter
r_mode:    ld e,#CF : jp onegetter
r_temp:    ld e,#D2 : jp onegetter

;; ------------------------------------------------------------------- clock

r_saytime: ld a,#DD : jp send
r_saydate: ld a,#DC : jp send
r_saytemp: ld a,#D1 : jp send

;; |TIME,@h%,@m%,@s%   -- the LAST parameter is at IX+0, so seconds first.
r_time:
    ld c,3
    call needc
    ld a,#D5 : call getone0     ; seconds -> IX+0
    ld a,#D4 : call getone2     ; minutes -> IX+2
    ld a,#D3 : jr  getone4      ; hours   -> IX+4

;; |DATE,@y%,@m%,@d%,@w%  -- weekday last, so it is at IX+0.
r_date:
    ld c,4
    call needc
    ld a,#D9 : call getone0     ; weekday
    ld a,#D8 : call getone2     ; date
    ld a,#D7 : call getone4     ; month
    ld a,#D6 : jr  getone6      ; year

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

;; Enter serial mode, send &FF then the command byte in A, and stay there.
sercmd:
    push af
    ld a,#F1
    call send
    ld a,#FF
    call send
    pop af
    jp send

r_mp3:
    ld c,1
    call needc
    ld a,#F1 : call send
    ld a,#FF : call send
    ld a,#11 : call send        ; play a track
    ld a,(ix+0) : jp send

r_mp3stop:  ld a,#16 : jp sercmd
r_mp3pause: ld a,#0E : jp sercmd
r_mp3next:  ld a,#01 : jp sercmd
r_mp3prev:  ld a,#02 : jp sercmd

r_mp3vol:
    ld c,1
    call needc
    ld a,#F1 : call send
    ld a,#FF : call send
    ld a,#06 : call send        ; set volume
    ld a,(ix+0) : jp send

;; |SERIAL,baudindex -- raw passthrough at the given rate. 6 is 31250.
r_serial:
    ld c,1
    call needc
    ld a,#F1 : call send
    ld a,#FF : call send
    ld a,#10 : call send        ; set the line
    ld a,(ix+0) : jp send

;; -------------------------------------------------------------------- MIDI

;; |MIDI    -- &EA, the Ultimate MIDI Card emulation. 31250 implicitly, both
;;             ports decoded, so MIDI IN reads back as well.
r_midi:
    ld a,#EA
    jp send

;; |MIDISER -- LS3's serial MIDI: serial mode at baud index 6, 31250.
r_midiser:
    ld a,#F1 : call send
    ld a,#FF : call send
    ld a,#10 : call send
    ld a,6   : jp send

;; |MIDIOFF -- the only way out of either. A bare &FF goes OUT OF THE WIRE as
;; MIDI System Reset rather than resetting the card, so it has to be &FF 20 --
;; and &FF 20 outside serial mode speaks allophone 20, which is how ALFSER
;; came to say "ehy". Worth one RSX to never think about again.
r_midioff:
    ld a,#FF : call send
    ld a,#20 : jp send

;; ------------------------------------------------------------------ rhythm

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
    and 3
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
    ld a,e
    call send
    ld a,(ix+4) : call send     ; start page   (first parameter)
    ld a,(ix+2) : call send     ; page count
    ;; HL = the address, DE = pages * 512. The count cannot live in BC,
    ;; because OUT (C),A needs BC for the port -- 16 bits of it, B included.
    ld l,(ix+0) : ld h,(ix+1)
    ld a,(ix+2)
    ld d,a
    ld e,0                      ; DE = pages * 256 ...
    sla d                       ; ... doubled is pages * 512
    ret

;; |PCMUP,page,pages,addr -- send the bytes.
r_pcmup:
    ld e,#F9
    call pcmxfer
    jp pcm_send
r_pcmplay:
    ld e,#FE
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

;; |PCMGET,page,pages,addr -- read them back into RAM.
r_pcmget:
    ld e,#F7
    call pcmxfer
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

;; --------------------------------------------------------------- ROM slots

;; |ROMUP,slot,addr -- 16 KB from RAM into one of the card's four slots.
;; A CPC reprogramming its own expansion ROM board, with no programmer.
r_romup:
    ld c,2
    call needc
    ld a,#F6
    call send
    ld a,(ix+2) : call send     ; the slot
    ld l,(ix+0) : ld h,(ix+1)
    ld bc,#4000
    jp pcm_send_rom
pcm_send_rom:
    ld de,SSA1
rom_out:
    ld a,(hl)
    out (c),a
    inc hl
    dec bc
    ld a,b
    or c
    jr nz,rom_out
    ret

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
    db "Slot set. Reset the CPC: it reads the ROM list only at boot.",13,10,0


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
msg_keys:  db "SPACE speaks the time, date and temperature.  Q quits.",0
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

r_reset:
    ld a,#FF
    jp send

r_led:
    ld c,1
    call needc
    ld a,#F0 : call send
    ld a,(ix+0) : jp send

r_echo:
    ld a,#C4
    jp send

r_help:
    call page
    ld hl,helptext
    jp puts

;; MODE 2 and a clean screen, for the two text pages. SCR SET MODE clears on
;; its own, but calling it when the machine is already in MODE 2 is not a
;; promise either way, so the window is cleared as well.
page:
    ld a,2
    call SCR_SET_MODE
    jp TXT_CLEAR_WINDOW

helptext:
    db "LambdaSpeak AI ROM 1.0",13,10,13,10
    db "speech   |SAY,s  |SPO,s  |SAYK,s  |PHON,s  |FLUSH  |STOP",13,10
    db "modes    |DECTALK |SSA1 |DKTRONICS |EMUSSA1 |EMUDK",13,10
    db "set      |VOLUME,n |VOICE,n |RATE,n |FLUSHDELAY,n",13,10
    db "read     |VERSION,@v% |MODE,@m% |TEMP,@t%",13,10
    db "clock    |SAYTIME |SAYDATE |SAYTEMP",13,10
    db "         |TIME,@h%,@m%,@s%   |DATE,@y%,@m%,@d%,@w%",13,10
    db "         |SETTIME,h,m,s      |SETDATE,y,m,d,w",13,10
    db "mp3      |MP3,n |MP3STOP |MP3PAUSE |MP3NEXT |MP3PREV",13,10
    db "         |MP3VOL,n |SERIAL,baud",13,10
    db "midi     |MIDI  |MIDISER  |MIDIOFF",13,10
    db "rhythm   |DRUM,v |DRUMHZ,v |DRUMOLD,c |AMDRUM",13,10
    db "pcm      |PCMUP,p,n,a |PCMPLAY,p,n,a |PCMGET,p,n,a",13,10
    db "         |PCMERASE |PCMTEST",13,10
    db "rom      |ROMUP,slot,addr |ROMNUM,slot,number",13,10
    db "clock+   |BIGCLOCK   info |LSINFO",13,10
    db "other    |RESET |LED,n |ECHO |LSAIHELP (or |LSHELP)",13,10,0

    include "bigfont.inc"

;; A ROM that does not fit is worth hearing about at build time.
    assert $-#C000 <= #4000

    defs #4000-($-#C000),#FF    ; a ROM is 16 KB whether it needs to be

    save "../roms/LSAI.ROM",#C000,#4000
