// Commander X16 Emulator
// Copyright (c) 2019 Michael Steil
// All rights reserved. License: 2-clause BSD

#ifndef _FAKE6502_H_
#define _FAKE6502_H_

#include <stdint.h>

extern void reset6502(bool c816);
extern void step6502();
extern void exec6502(uint32_t tickcount);
extern void nmi6502();
extern void update_irq_state(uint64_t active_tick);
extern uint64_t clockticks6502;
extern uint8_t penaltyio;
extern uint64_t opticks;
extern uint8_t waiting;
extern bool warn_rockwell;

#endif
