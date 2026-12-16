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

