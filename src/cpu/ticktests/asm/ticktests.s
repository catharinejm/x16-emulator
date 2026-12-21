.ifdef BUILD_65C02
.include "ticktests_c02.inc"
.else
.include "ticktests_c816.inc"
.endif
