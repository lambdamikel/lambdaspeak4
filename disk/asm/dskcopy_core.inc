; dskcopy_core.inc -- DSKCOPY's engine, assembled to run at &4000. Included by
; dskcopy.asm (DSKCOPY.BIN, for DSKCOPY.BAS) and by rom/lsairom.asm (|DSKCOPY,
; which copies it to &4000 and calls it there), so the two are the same code.
; Every label is dc_ so it can sit beside the ROM's own. LambdaSpeak 4, GPL-3.


    jp dc_start                ; &4000
dc_status: db 0                ; &4003
dc_count:  db 0                ; &4004
dc_firstr: db 0                ; &4005
dc_badr:   db 0                ; &4006
dc_rbuf:    ds 7                ; &4007-&400D

dc_CARD    equ #FBF6           ; the card's drive: dc_status here, data at +1
dc_OWN     equ #FB7E           ; drive A's controller: dc_status here, data at +1
dc_MOTOR   equ #FA7E
dc_BUF     equ #4600           ; 9 sectors of 512: &4600-&57FF
dc_MAXSEC  equ 9

dc_fdc:    dw 0                ; the controller being talked to
dc_trk:    db 0
dc_opc:    db 0
dc_idp:    dw 0
dc_bufp:   dw 0
dc_left:   db 0
dc_tries:  dw 0
dc_xvec:   dw 0                ; the execution phase dc_pass() runs
dc_cmdbuf: ds 9

dc_start:
    cp 1
    jr z,dc_go
    ld a,9
    ld (dc_status),a
    ret
dc_go:
    ld a,(ix+0)
    ld (dc_trk),a
    di
    xor a
    ld (dc_status),a
    ld (dc_count),a
    ld (dc_firstr),a
    ld (dc_badr),a

    ; ---- the card's drive: which sectors this track has, then their data
    ld hl,dc_CARD
    ld (dc_fdc),hl
    call dc_probe              ; is the card's drive really on this port?
    jp nz,dc_nocard
    call dc_results            ; anything dc_left over from before
    ld a,(dc_trk)
    call dc_seek
    jr z,dc_c1
    ld a,1                  ; no disc in the card's drive
    ld (dc_status),a
    jp dc_fin
dc_c1:
    call dc_readids
    jp nz,dc_fin
    ld hl,dc_xread
    ld (dc_xvec),hl
    ld a,#46                ; READ DATA
    call dc_pass
    jr z,dc_c2
    ld a,3
    ld (dc_status),a
    jp dc_fin

    ; ---- drive A: dc_format the track with the same ids, write, read back
dc_c2:
    ld hl,dc_OWN
    ld (dc_fdc),hl
    call dc_probe              ; and is there a controller for drive A?
    jp nz,dc_noown
    call dc_results
    call dc_ready
    jp nz,dc_fin
    ld a,(dc_trk)
    or a
    jr nz,dc_c3
    call dc_recal              ; track 0: dc_start from a known place
    jr nz,dc_nodrv
    ld b,100                ; and give the motor a full second
dc_c2w:
    push bc
    call dc_wait10
    pop bc
    djnz dc_c2w
dc_c3:
    ld a,(dc_trk)
    call dc_seek
    jr nz,dc_nodrv
    call dc_wait10             ; let the head settle
    call dc_wait10
    call dc_format
    jp nz,dc_fin
    ld hl,dc_xwrite
    ld (dc_xvec),hl
    ld a,#45                ; WRITE DATA
    call dc_pass
    jr z,dc_c4
    ld a,(dc_rbuf+1)
    and 2                   ; NW: not writable
    ld a,4
    jr nz,dc_c3s
    ld a,6
dc_c3s:
    ld (dc_status),a
    jp dc_fin
dc_c4:
    ld hl,dc_xverify
    ld (dc_xvec),hl
    ld a,#46
    call dc_pass
    jp z,dc_fin
    ld a,7
    ld (dc_status),a
dc_fin:
    ei
    ret
dc_nodrv:
    ld a,8
    ld (dc_status),a
    jp dc_fin
dc_nocard:
    ld a,11
    ld (dc_status),a
    jp dc_fin
dc_noown:
    ld a,10
    ld (dc_status),a
    jp dc_fin

; Z if something answering like a uPD765 is at (dc_fdc): idle and waiting for a
; command, after taking any result bytes it still held. An empty port is no
; controller at all -- the bus floats, &FF or &78 -- and without this check
; every wait below would spin for ever with the interrupts off.
dc_probe:
    ld bc,(dc_fdc)
    ld de,0
dc_pb1:
    in a,(c)
    and #C0
    cp #80                  ; RQM, and DIO clear: dc_ready for a command
    ret z
    cp #C0                  ; a result byte waiting: take it
    jr nz,dc_pb2
    inc c
    in a,(c)
    dec c
dc_pb2:
    dec de
    ld a,d
    or e
    jr nz,dc_pb1
    inc a                   ; NZ: nothing there behaves like a controller
    ret

; ---- one command on every sector of the track -----------------------------
; A = opcode, (dc_xvec) = the execution phase. Z if every sector went through;
; NZ with (dc_badr) set if one did not.
dc_pass:
    ld (dc_opc),a
    ld hl,dc_IDS
    ld (dc_idp),hl
    ld hl,dc_BUF
    ld (dc_bufp),hl
    ld a,(dc_count)
    ld (dc_left),a
dc_ps1:
    call dc_rwcmd
    ld hl,(dc_bufp)
    ld d,0                  ; dc_xverify's mismatch flag
    call dc_xcall
    push de
    call dc_results
    pop de
    ld a,d
    or a
    jr nz,dc_psbad
    call dc_resok
    jr nz,dc_psbad
    ld hl,(dc_idp)
    ld de,4
    add hl,de
    ld (dc_idp),hl
    ld hl,(dc_bufp)
    ld de,512
    add hl,de
    ld (dc_bufp),hl
    ld hl,dc_left
    dec (hl)
    jr nz,dc_ps1
    xor a
    ret
dc_psbad:
    ld hl,(dc_idp)
    inc hl
    inc hl
    ld a,(hl)
    ld (dc_badr),a
    ld a,1
    or a
    ret

dc_xcall:                      ; jump to (dc_xvec) with HL intact
    push hl
    ld hl,(dc_xvec)
    ex (sp),hl
    ret

; READ DATA or WRITE DATA for the sector at (dc_idp): C H R N, EOT = R
dc_rwcmd:
    ld a,(dc_opc)
    ld (dc_cmdbuf),a
    xor a
    ld (dc_cmdbuf+1),a         ; drive 0, head 0
    ld hl,(dc_idp)
    ld de,dc_cmdbuf+2
    ld bc,4
    ldir
    ld a,(dc_cmdbuf+4)
    ld (dc_cmdbuf+6),a
    ld a,#2A
    ld (dc_cmdbuf+7),a
    ld a,#FF
    ld (dc_cmdbuf+8),a
    ld hl,dc_cmdbuf
    ld e,9
    jp dc_send

; Z if the result says the command worked. Without a TC line a CPC ends every
; read and write by running off the end of the track: ST0 abnormal with only
; EN in ST1 is the normal end.
dc_resok:
    ld a,(dc_rbuf)
    and #C0
    ret z
    cp #40
    ret nz
    ld a,(dc_rbuf+1)
    cp #80
    ret nz
    ld a,(dc_rbuf+2)
    or a
    ret

; ---- the card's drive: the track's ids, in the order they dc_pass the head ----
dc_readids:
    ld hl,dc_IDS
    ld (dc_idp),hl
    xor a
    ld (dc_count),a
dc_ri1:
    ld a,#4A                ; READ ID
    ld (dc_cmdbuf),a
    xor a
    ld (dc_cmdbuf+1),a
    ld hl,dc_cmdbuf
    ld e,2
    call dc_send
    call dc_results
    ld a,(dc_rbuf)
    and #C0
    jr z,dc_ri2
    ld a,(dc_count)
    or a
    jr nz,dc_riend
    ld a,1                  ; no track here: the end of the disc
    ld (dc_status),a
    or a
    ret
dc_ri2:
    ld a,(dc_count)
    or a
    jr z,dc_riadd
    ld hl,dc_IDS               ; back round to the first id?
    ld de,dc_rbuf+3
    ld b,4
dc_ric:
    ld a,(de)
    cp (hl)
    jr nz,dc_riadd
    inc hl
    inc de
    djnz dc_ric
    jr dc_riend
dc_riadd:
    ld a,(dc_count)
    cp 18
    jr nc,dc_ribad
    ld hl,dc_rbuf+3
    ld de,(dc_idp)
    ld bc,4
    ldir
    ld (dc_idp),de
    ld hl,dc_count
    inc (hl)
    jr dc_ri1
dc_riend:
    ld a,(dc_count)
    cp dc_MAXSEC+1
    jr nc,dc_ribad
    ld b,a
    ld hl,dc_IDS+3
dc_rin:
    ld a,(hl)
    cp 2                    ; 512 bytes
    jr nz,dc_ribad
    inc hl
    inc hl
    inc hl
    inc hl
    djnz dc_rin
    ld a,(dc_IDS+2)
    ld (dc_firstr),a
    xor a
    ret
dc_ribad:
    ld a,2
    ld (dc_status),a
    or a
    ret

; ---- drive A ---------------------------------------------------------------
dc_format:
    ld a,#4D                ; FORMAT TRACK, MFM
    ld (dc_cmdbuf),a
    xor a
    ld (dc_cmdbuf+1),a
    ld a,2
    ld (dc_cmdbuf+2),a         ; N
    ld a,(dc_count)
    ld (dc_cmdbuf+3),a         ; SC
    ld a,#52
    ld (dc_cmdbuf+4),a         ; the gap AMSDOS formats with
    ld a,#E5
    ld (dc_cmdbuf+5),a         ; filler
    ld hl,dc_cmdbuf
    ld e,6
    call dc_send
    ld hl,dc_IDS               ; the ids, four bytes a sector
    call dc_xwrite
    call dc_results
    ld a,(dc_rbuf+1)
    and 2
    jr nz,dc_fmwp
    ld a,(dc_rbuf)
    and #C0
    ret z
    ld a,5
    ld (dc_status),a
    or a
    ret
dc_fmwp:
    ld a,4
    ld (dc_status),a
    or a
    ret

dc_ready:                      ; motor on; Z once drive A says it is dc_ready
    ld bc,dc_MOTOR
    ld a,1
    out (c),a
    ld hl,0
    ld (dc_tries),hl
dc_rd1:
    ld a,#04                ; SENSE DRIVE STATUS
    ld (dc_cmdbuf),a
    xor a
    ld (dc_cmdbuf+1),a
    ld hl,dc_cmdbuf
    ld e,2
    call dc_send
    call dc_results
    ld a,(dc_rbuf)
    and #20                 ; RY
    jr nz,dc_rdok
    call dc_wait10
    ld hl,(dc_tries)
    inc hl
    ld (dc_tries),hl
    ld a,l
    cp 250
    jr c,dc_rd1
    ld a,8
    ld (dc_status),a
    or a
    ret
dc_rdok:
    ld hl,(dc_tries)
    ld a,h
    or l
    ret z                   ; dc_ready straight away
    ld b,40                 ; it has only just spun up: a little more
dc_rd2:
    push bc
    call dc_wait10
    pop bc
    djnz dc_rd2
    xor a
    ret

; ---- either controller -----------------------------------------------------
dc_seek:                       ; A = cylinder
    push af
    call dc_clrint
    pop af
    ld (dc_cmdbuf+2),a
    ld a,#0F
    ld (dc_cmdbuf),a
    xor a
    ld (dc_cmdbuf+1),a
    ld hl,dc_cmdbuf
    ld e,3
    call dc_send
    jr dc_sense
dc_recal:
    call dc_clrint
    ld a,#07
    ld (dc_cmdbuf),a
    xor a
    ld (dc_cmdbuf+1),a
    ld hl,dc_cmdbuf
    ld e,2
    call dc_send
dc_sense:                      ; wait for the dc_seek to end; Z if it ended well
    ld hl,0
    ld (dc_tries),hl
dc_se1:
    ld hl,(dc_tries)
    inc hl
    ld (dc_tries),hl
    ld a,h
    cp #40
    jr nc,dc_sebad
    ld a,#08                ; SENSE INTERRUPT STATUS
    ld (dc_cmdbuf),a
    ld hl,dc_cmdbuf
    ld e,1
    call dc_send
    call dc_results
    ld a,(dc_rbuf)
    cp #80                  ; nothing to report yet
    jr z,dc_se1
    and #20                 ; not a dc_seek ending
    jr z,dc_se1
    ld a,(dc_rbuf)
    and #F8                 ; normal, dc_seek end, no equipment check, dc_ready
    cp #20
    ret
dc_sebad:
    ld a,1
    or a
    ret

dc_clrint:                     ; collect any interrupt still pending (a drive's
    ld d,8                  ; dc_ready line changing, an earlier dc_seek), so the
dc_ci1:                        ; next SENSE INT answers for our own dc_seek
    ld a,#08
    ld (dc_cmdbuf),a
    ld hl,dc_cmdbuf
    ld e,1
    push de
    call dc_send
    call dc_results
    pop de
    ld a,(dc_rbuf)
    cp #80
    ret z
    dec d
    jr nz,dc_ci1
    ret

dc_send:                       ; HL = the bytes, E = how many
    ld bc,(dc_fdc)
dc_sd1:
    in a,(c)
    add a,a
    jr nc,dc_sd1               ; RQM
    add a,a
    jr c,dc_sdin               ; it has a byte for us first
    inc c
    ld a,(hl)
    out (c),a
    dec c
    inc hl
    call dc_tick
    dec e
    jr nz,dc_sd1
    ret
dc_sdin:
    inc c
    in a,(c)
    dec c
    call dc_tick
    jr dc_sd1

dc_results:                    ; the result phase into dc_rbuf, at most 7 bytes kept
    ld hl,dc_rbuf
    ld e,7
    ld d,16                 ; and at most 16 read: a result is never longer
    ld bc,(dc_fdc)
dc_rs1:
    in a,(c)
    jp p,dc_rs1                ; RQM
    and #40
    ret z                   ; it wants a command again: that was all
    dec d
    ret z
    inc c
    in a,(c)
    dec c
    inc e
    dec e
    jr z,dc_rs2
    ld (hl),a
    inc hl
    dec e
dc_rs2:
    call dc_tick
    jr dc_rs1

dc_tick:                       ; a moment for the dc_status to settle
    push af
    ld a,6
dc_tk1:
    dec a
    jr nz,dc_tk1
    pop af
    ret

dc_wait10:                     ; about 10 ms
    ld bc,1250
dc_w1:
    dec bc
    ld a,b
    or c
    jr nz,dc_w1
    ret

; ---- execution phases: HL = the buffer; no time to spare in these ----------
dc_xread:
    ld bc,(dc_fdc)
dc_xr1:
    in a,(c)
    jp p,dc_xr1
    and #20
    ret z
    inc c
    in a,(c)
    dec c
    ld (hl),a
    inc hl
    jr dc_xr1

dc_xwrite:
    ld bc,(dc_fdc)
dc_xw1:
    in a,(c)
    jp p,dc_xw1
    and #20
    ret z
    inc c
    ld a,(hl)
    out (c),a
    dec c
    inc hl
    jr dc_xw1

dc_xverify:                    ; D becomes 1 on the first byte that differs
    ld bc,(dc_fdc)
dc_xv1:
    in a,(c)
    jp p,dc_xv1
    and #20
    ret z
    inc c
    in a,(c)
    dec c
    cp (hl)
    jr z,dc_xv2
    ld d,1
dc_xv2:
    inc hl
    jr dc_xv1

dc_IDS:    ds 18*4             ; the track's ids, C H R N each

    assert $ <= dc_BUF
