.include "65816.inc"

.bss
.res 252
ABS: .res 16
.assert <(ABS + 4) = 0 , error, "ABS must be 4 bytes before the a page boundary"

.zeropage
.res 4 ;; padding so we can still access values with dp incremented
ZP: .res 4
.res 4 ;; this is "ZP" when D=0004
ZPPTR: .dword ABS
.dword ABS ;; this is ZPPTR when D=0004

.proc absolute
.code
    adc a:ABS
    and a:ABS
    bit a:ABS
    cmp a:ABS
    cpx a:ABS
    cpy a:ABS
    eor a:ABS
    lda a:ABS
    ldx a:ABS
    ldy a:ABS
    ora a:ABS
    sbc a:ABS
    sta a:ABS
    stx a:ABS
    sty a:ABS
    stz a:ABS
    rts
.endproc

.proc absolute_jmp
.code
    jmp :+
:   rts
.endproc

.proc absolute_jsr
.code
    jsr :+
:   rts
.endproc

.proc absolute_rmw
.code
    asl a:ABS
    dec a:ABS
    inc a:ABS
    lsr a:ABS
    rol a:ABS
    ror a:ABS
    trb a:ABS
    tsb a:ABS
    rts
.endproc

.proc absolute_indx_jmp
.data
TARGET: .addr target
.code
    jmp (TARGET,X)
target:
    rts
.endproc

.proc absolute_indx_jsr
.data
TARGET: .addr target
.code
    jsr (TARGET,X)
target:
    rts
.endproc

.proc absolute_ind_jml
.data
TARGET: .faraddr target
.code
    jml (TARGET)
target:
    rts
.endproc

.proc absolute_ind_jmp
.data
TARGET: .addr target
.code
    jmp (TARGET)
target:
    rts
.endproc

.proc absolute_long
.code
    adc f:ABS
    and f:ABS
    cmp f:ABS
    eor f:ABS
    lda f:ABS
    ora f:ABS
    sbc f:ABS
    sta f:ABS

    rts
.endproc

.proc absolute_long_jml
.code
    jml f:ret
ret:
    rts
.endproc

.proc absolute_long_jsl
.code
    jsl f:longret
    rts
longret:
    rtl
.endproc

.proc absolute_long_x
.code
    adc f:ABS,X
    and f:ABS,X
    cmp f:ABS,X
    eor f:ABS,X
    lda f:ABS,X
    ora f:ABS,X
    sbc f:ABS,X
    sta f:ABS,X

    rts
.endproc

.proc absolute_x
.code
    adc a:ABS,X
    and a:ABS,X
    bit a:ABS,X
    cmp a:ABS,X
    eor a:ABS,X
    lda a:ABS,X
    ldy a:ABS,X
    ora a:ABS,X
    sbc a:ABS,X
    sta a:ABS,X
    stz a:ABS,X
    rts
.endproc

.proc absolute_x_rmw
.code
    asl a:ABS,X
    dec a:ABS,X
    inc a:ABS,X
    lsr a:ABS,X
    rol a:ABS,X
    ror a:ABS,X
    rts
.endproc

.proc absolute_y
.code
    ldy #0
    adc a:ABS,Y
    and a:ABS,Y
    cmp a:ABS,Y
    eor a:ABS,Y
    lda a:ABS,Y
    ldx a:ABS,Y
    ora a:ABS,Y
    sbc a:ABS,Y
    sta a:ABS,Y
    rts
.endproc

.proc accum
.code
    asl
    dec
    inc
    lsr
    rol
    ror
    rts
.endproc

.proc block_move
.code
    clc
    xce
    php
    bcs done ;; don't test in emulation
    A8
    lda 1,S
    and #$30
    bne done ;; don't test unless M=0 and I=0
.a16
.i16
    lda #0
    ldx #ABS
    ldy #ABS+1
    mvn #0, #0

    lda #0
    ldx #ABS+1
    ldy #ABS+2
    mvp #0, #0
done:
    plp
    xce
    rts
.endproc
.a8
.i8

.proc direct
.code
    adc ZP
    and ZP
    bit ZP
    cmp ZP
    cpx ZP
    cpy ZP
    eor ZP
    lda ZP
    ldx ZP
    ldy ZP
    ora ZP
    sbc ZP
    sta ZP
    stx ZP
    sty ZP
    stz ZP
    rts
.endproc

.proc direct_rmw
.code
    asl ZP
    dec ZP
    inc ZP
    lsr ZP
    rol ZP
    ror ZP
    trb ZP
    tsb ZP
    rts
.endproc

.proc direct_indx
.code
    adc (ZPPTR,X)
    and (ZPPTR,X)
    cmp (ZPPTR,X)
    eor (ZPPTR,X)
    lda (ZPPTR,X)
    ora (ZPPTR,X)
    sbc (ZPPTR,X)
    sta (ZPPTR,X)
    rts
.endproc

.proc direct_ind
.code
    adc (ZPPTR)
    and (ZPPTR)
    cmp (ZPPTR)
    eor (ZPPTR)
    lda (ZPPTR)
    ora (ZPPTR)
    sbc (ZPPTR)
    sta (ZPPTR)
    rts
.endproc

.proc direct_indy
.code
    adc (ZPPTR),Y
    and (ZPPTR),Y
    cmp (ZPPTR),Y
    eor (ZPPTR),Y
    lda (ZPPTR),Y
    ora (ZPPTR),Y
    sbc (ZPPTR),Y
    sta (ZPPTR),Y
    rts
.endproc

.proc direct_long_indy
.code
    adc [ZPPTR],Y
    and [ZPPTR],Y
    cmp [ZPPTR],Y
    eor [ZPPTR],Y
    lda [ZPPTR],Y
    ora [ZPPTR],Y
    sbc [ZPPTR],Y
    sta [ZPPTR],Y
    rts
.endproc

.proc direct_long_ind
.code
    adc [ZPPTR]
    and [ZPPTR]
    cmp [ZPPTR]
    eor [ZPPTR]
    lda [ZPPTR]
    ora [ZPPTR]
    sbc [ZPPTR]
    sta [ZPPTR]
    rts
.endproc

.proc direct_x
.code
    adc ZP,X
    and ZP,X
    bit ZP,X
    cmp ZP,X
    eor ZP,X
    ldy ZP,X
    ora ZP,X
    sbc ZP,X
    sta ZP,X
    sty ZP,X
    stz ZP,X
    rts
.endproc

.proc direct_x_rmw
.code
    asl ZP,X
    dec ZP,X
    inc ZP,X
    lsr ZP,X
    rol ZP,X
    ror ZP,X
    rts
.endproc

.proc direct_y
.code
    ldx ZP, Y
    stx ZP, Y
    rts
.endproc

.proc immed
.code
.a16 ;; 16-bit immeds will be $EAxx which will become an 8-bit immed followed by nop in 8-bit mode
.i16
    adc #$EA00
    and #$EA00
    bit #$EA00
    cmp #$EA00
    cpx #$EA00
    cpy #$EA00
    eor #$EA00
    lda #$EA00
    ldx #$EA00
    ldy #$EA00
    ora #$EA00
    sbc #$EA00

    rep #0
    sep #0
    rts
.a8
.i8
.endproc

.proc implied
.code
    clc
    cld
    cli
    clv
    dex
    dey
    inx
    iny
    nop
    sec
    sed
    sei
    tax
    tay
    tcd
    tcs
    tdc
    tsc
    tsx
    txa
    txs
    txy
    tya
    tyx
    xba
    xce
    xce
    rts
.endproc

;; no stp or wai

.proc stack_push_pull
.code
    pha
    phb
    php
    phd
    phk
    phx
    phy

    ply
    plx
    plb ;; paired with phk! guaranteed to be 1-byte. no plk
    pld
    plp
    plb
    pla
    rts
.endproc

.proc stack_pea
.code
    pea ret-1
ret:
    rts
.endproc

.proc stack_pei
.zeropage
TARGET: .dword ret-1
.dword ret-1 ;; and offset by 4
.code
    pei (TARGET)
ret:
    rts
.endproc

.proc stack_per
.code
    per ret-1
ret:
    rts
.endproc

.proc stack_rti
.code
    tsc ;; save stack pointer
    phb
    pea ret
    php
    rti
ret:
    tcs ;; restore stack ptr, discarding b if we're in emu
    rts
.endproc

.proc stack_rts
.code
    pea ret-1
ret:
    rts
.endproc

.proc stack_rtl
.code
    phb
    pea ret-1
    rtl
ret:
    rts
.endproc

;; skip brk and cop

.proc stack_rel
.code
    pha
    adc 1,S
    and 1,S
    cmp 1,S
    eor 1,S
    lda 1,S
    ora 1,S
    sbc 1,S
    sta 1,S
    pla
    rts
.endproc

.proc stack_rel_indy
.code
.a16
    lda #$EA05
    pha
    lda #$EA00
    pha ;; addr will either be $EA00 or $0500. both are safe to write to
    ldy #0
    adc (1,S),Y
    and (1,S),Y
    cmp (1,S),Y
    eor (1,S),Y
    lda (1,S),Y
    ora (1,S),Y
    sbc (1,S),Y
    sta (1,S),Y
    pla
    pla
    rts
.endproc
.a8

.pushseg
.segment "BRANCHES"
.proc relative
    sec
    bcc :+
:   clc
    bcc :+
:   sec
    bcs :+
:   clc
    bcs :+

    lda #1
    beq :+
:   lda #0
    beq :+
:   bmi :+
:   dec ;; $ff
    bmi :+
:   inc ;; $00
    bne :+
:   dec ;; $ff
    bne :+
:   bpl :+
:   inc ;; $00
    bpl :+
:   clv
    bvc :+
:   lda #$7f
    adc #2
    bvc :+
:   clv
    bvs :+
:   clc
    adc #$80
    bvs :+
:
    bra :+
:
    brl :+
:
    rts
.endproc
.assert >* = >relative, error, "relative branches cross a page boundary"

.org $fde0
.proc test_page_cross_branches
    clc
    bcc bcc_target
bcc_source:
bcs_target:
    lda #0
    beq beq_target
beq_source:
bne_target:
    lda #0
    bpl bpl_target
bpl_source:
bmi_target:
    clv
    bvc bvc_target
bvc_source:
bvs_target:
    bra bra_target
bra_source:
.org $fe00
bcc_target:
    sec
    bcs bcs_target
bcs_source:
beq_target:
    inc
    bne bne_target
bne_source:
bpl_target:
    dec
    bmi bmi_target
bmi_source:
bvc_target:
    lda #$7f
    adc #1
    bvs bvs_target
bvs_source:
bra_target:
    rts

.assert .hibyte(bcc_target) <> .hibyte(bcc_source), error, "bcc does not cross page"
.assert .hibyte(bcs_target) <> .hibyte(bcs_source), error, "bcs does not cross page"
.assert .hibyte(beq_target) <> .hibyte(beq_source), error, "beq does not cross page"
.assert .hibyte(bne_target) <> .hibyte(bne_source), error, "bne does not cross page"
.assert .hibyte(bpl_target) <> .hibyte(bpl_source), error, "bpl does not cross page"
.assert .hibyte(bmi_target) <> .hibyte(bmi_source), error, "bmi does not cross page"
.assert .hibyte(bvc_target) <> .hibyte(bvc_source), error, "bvc does not cross page"
.assert .hibyte(bvs_target) <> .hibyte(bvs_source), error, "bvs does not cross page"
.assert .hibyte(bra_target) <> .hibyte(bra_source), error, "bra does not cross page"
.endproc

.popseg
