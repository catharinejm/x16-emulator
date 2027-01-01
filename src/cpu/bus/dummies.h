#pragma once

#ifndef STATIC
#define STATIC
#endif

STATIC void imp(); //implied
STATIC void imp8(); // brk / cop / wdm & some 65C02 NOPs
STATIC void acc(); //accumulator
STATIC void imm8();
STATIC void immm(); //immediate, 16bit if M = 0
STATIC void immx(); //immediate, 16bit if X = 0
STATIC void imm16();

STATIC void zp(); //zero-page
STATIC void zpx(); //zero-page,X
STATIC void zpy(); //zero-page,Y
STATIC void rel(); //relative for branch ops (8-bit immediate value, sign-extended)
STATIC void rel16(); //relative for PER and BRL (16-bit immediate value)
STATIC void abso(); //absolute
STATIC void absl(); // absolute long
STATIC void absx(); //absolute,X
STATIC void abslx(); // absolute long, X
STATIC void absy(); //absolute,Y
STATIC void ind(); //indirect - used for jmp, which assumes the pointer is in bank 0!
STATIC void aindl(); // [addr]    uint16_t eahelp, eahelp2;
STATIC void ind0(); // (zp)
STATIC void indl0(); // [dp]
STATIC void indx(); // (indirect,X)
STATIC void indy(); // (indirect),Y
STATIC void indly(); // [dp],Y
STATIC void ind0p(); // (zp) used by PEI, which doesn't do wraparound calculations

STATIC void zprel(); // zero-page, relative for branch ops (8-bit immediatel value, sign-extended) - only used for the 65C02's Rockwell extensions
STATIC void sr(); // absolute,S
STATIC void sridy(); // (indirect,S),Y
STATIC void bmv(); // block move

STATIC void ainx();         // absolute indexed branch

struct regs regs;

//helper variables
uint64_t instructions = 0; //keep track of total instructions executed
uint64_t clockticks6502 = 0, clockgoal6502 = 0;
uint8_t opcode;
uint16_t opcode_addr;

bool warn_rockwell = true;

uint8_t waiting = 0;

// uint8_t read6502(uint16_t, uint8_t) { return 0xFF; }
// void write6502(uint16_t, uint8_t, uint8_t) {  }
