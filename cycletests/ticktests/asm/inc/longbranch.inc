.macro jmp_ Addr
jmp Addr
.assert Addr - * > 127 || Addr - * < -128, warning, "use branching variant"
.endmacro

.define jra jmp_

.macro jcc Addr
.local carry_set
    bcs carry_set
    jmp_ Addr
carry_set:
.endmacro

.macro jcs Addr
.local carry_clear
    bcc carry_clear
    jmp_ Addr
carry_clear:
.endmacro

.macro jeq Addr
.local not_equal
    bne not_equal
    jmp_ Addr
not_equal:
.endmacro

.macro jne Addr
.local is_equal
    beq is_equal
    jmp_ Addr
is_equal:
.endmacro
