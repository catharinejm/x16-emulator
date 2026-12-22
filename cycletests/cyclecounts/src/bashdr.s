.import __CODE_LOAD__

.segment "BASHDR"
.word $0801
.org $0801
.word __CODE_LOAD__ - 2
.byte $45,$00,$9e
.byte "$80D"
.byte $00,$00,$00
