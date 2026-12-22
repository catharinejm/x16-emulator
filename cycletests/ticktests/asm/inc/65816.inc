.macro A8
    sep #$20
.a8
.endmacro

.macro I8
    sep #$10
.i8
.endmacro

.macro AI_8
    sep #$30
.a8
.i8
.endmacro

.macro A16
    rep #$20
.a16
.endmacro

.macro I16
    rep #$10
.i16
.endmacro

.macro AI_16
    rep #$30
.a16
.i16
.endmacro

.macro mvblkr Src, Dest, Len
.assert .asize = 16 && .isize = 16, error, "mvblkr: 16-bit mem and index required"
.assert Len > 0 && Len <= $10000, error, "mvblkr: len must be between 1 and 65536 ($10000), inclusive"
.assert Src = (Src & $ffff) && Dest = (Dest & $ffff), error, "mvblkr: src and dest must be 16-bit unsigned"
.assert Src <> Dest, error, "mvblkr: src and dest are the same address"
.assert Src >= Dest || Src + Len <= Dest, error, "mvblkr: dest overlaps end of src, use mvblkf"
    ldx # (Src)
    ldy # (Dest)
    lda # ((Len) - 1) & $ffff
    mvn 0, 0
    ;; MVN mnemonics: N = 'negative', as in backwards in memory
    ;;                N = 'next', as in .X and .Y are incremented
    ;;
    ;; This is confusing, but it means copy from first byte to last, which
    ;; always works for copying from high to low address, and also works if the
    ;; destination is past the end of the source. Otherwise, the start of dest
    ;; gets duplicated as fake source bytes at the end of dest.
.endmacro

.macro mvblkf Src, Dest, Len
.assert .asize = 16 && .isize = 16, error, "mvblkf: 16-bit mem and index required"
.assert Len > 0 && Len <= $10000, error, "mvblkf: len must be between 1 and 65536 ($10000), inclusive"
.assert Src = (Src & $ffff) && Dest = (Dest & $ffff), error, "mvblkf: src and dest must be 16-bit unsigned"
.assert Src <> Dest, error, "mvblkf: src and dest are the same address"
.assert Src <= Dest || Dest + Len <= Src, error, "mvblkf: src overlaps end of dest, use mvblkr"
    ldx # ((Src) + (Len) - 1) & $ffff
    ldy # ((Src) + (Len) - 1) & $ffff
    lda # ((Len) - 1) & $ffff
    mvp 0, 0
    ;; MVP mnemonics: P = 'positive', as in forwards in memory
    ;;                P = 'previous', as in .X and .Y are decremented
    ;;
    ;; This is confusing, but it means copy from last byte to first, which
    ;; always works for copying from low to high address, and also works if the
    ;; source is past the end of the destination. Otherwise, the end of dest
    ;; gets duplicated as fake source bytes at the start of dest.
.endmacro
