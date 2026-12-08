// Commander X16 Emulator
// Copyright (c) 2019 Michael Steil
// All rights reserved. License: 2-clause BSD

#include "via.h"
#include "i2c.h"
#include "memory.h"
#include "serial.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>
//XXX
#include "glue.h"
#include "joystick.h"
#include "dylib.h"
#include "user_pins.h"

#define CA1 (1 << 0)
#define CA2 (1 << 1)
#define CB1 (1 << 2)
#define CB2 (1 << 3)

typedef struct {
	uint16_t timer_count[2];
	uint8_t registers[15];
	bool timer_running[2];
	uint8_t cacb;
	bool timer_loaded[2];
	bool irq_changed; // true iff the irq status changed on this cycle
	// if irq_changed is true, observable irq status is the opposite of what it reads. I.e. if it's
	// active in registers, it's still inactive one more cycle, and vice versa. This simulates the
	// 1-cycle lag between pulling/releasing IRQB and the cpu detecting the level change. If we
	// tracked the precice cycle count on which a level change happened, then the cpu could decide
	// whether it "saw" the change, but that is considerably more complicated to implement. (Ask how I
	// know ;_;) Plus the other peripherals are not locked to PHI2, so really only the VIAs have a
	// well defined, cycle-precise interaction with the CPU.
} via_t;

static via_t via[2];

// only internal logic is handled here, see via1/2 calls for external
// operations specific to each unit

static void
via_init(via_t *via)
{
	// timer latches, timer counters and SR are not cleared
	for (int i = 0; i < 4; i++) via->registers[i] = 0;
	for (int i = 11; i < 15; i++) via->registers[i] = 0;
	via->timer_running[0] = false;
	via->timer_running[1] = false;
	via->cacb = 0;
	via->timer_loaded[0] = false;
	via->timer_loaded[1] = false;
	via->irq_changed = false;
}

static bool via_irq(via_t *via) {
	return (via->registers[13] & via->registers[14]) != 0;
}

static void
via_clear_pra_irqs(via_t *via)
{
	via->registers[13] &= ~0x02;
	if ((via->registers[12] & 0b00001010) != 0b00000010) {
		via->registers[13] &= ~0x01;
	}
}

static void
via_clear_prb_irqs(via_t *via)
{
	via->registers[13] &= ~0x10;
	if ((via->registers[12] & 0b10100000) != 0b00100000) {
		via->registers[13] &= ~0x08;
	}
}

static uint8_t
via_read(via_t *via, uint8_t reg, bool debug)
{
	uint8_t ifr;
	bool    irq;
	uint8_t value;
	bool started_with_irq = via_irq(via);
	switch (reg) {
		case 0: // IRB
			if (!debug) via_clear_prb_irqs(via);
			value = via->registers[0];
			break;
		case 1: // IRA
		case 15:
			if (!debug) via_clear_pra_irqs(via);
			value = via->registers[1];
			break;
		case 4: // T1L
			if (!debug) via->registers[13] &= ~0x40;
			value = (uint8_t)(via->timer_count[0] & 0xff);
			break;
		case 5: // T1H
			value = (uint8_t)(via->timer_count[0] >> 8);
			break;
		case 8: // T2L
			if (!debug) via->registers[13] &= ~0x20;
			value = (uint8_t)(via->timer_count[1] & 0xff);
			break;
		case 9: // T2H
			value = (uint8_t)(via->timer_count[1] >> 8);
			break;
		case 10: // SR
			if (!debug) via->registers[13] &= ~0x04;
			value = via->registers[10];
			break;
		case 13: // IFR
			ifr = via->registers[13];
			irq = (ifr & via->registers[14]) != 0;
			value = ((uint8_t)irq << 7) | ifr;
			break;
		case 14: // IER
			value = via->registers[14] | 0x80;
			break;
		default:
			value = via->registers[reg];
			break;
	}
	via->irq_changed = started_with_irq != via_irq(via);
	return value;
}

static void
via_write(via_t *via, uint8_t reg, uint8_t value)
{
	bool started_with_irq = via_irq(via);
	switch (reg) {
		case 0: // ORB
			via_clear_prb_irqs(via);
			via->registers[0] = value;
			break;
		case 1: // ORA
		case 15:
			via_clear_pra_irqs(via);
			via->registers[1] = value;
			break;
		case 4: // T1L
			via->registers[6] = value;
			break;
		case 5: // T1H
		case 7: // T1LH
			via->registers[13] &= ~0x40;
			via->registers[7] = value;
			if (reg == 5) {
				// the counter load will be redone in the next via_step, but do
				// it here so it's properly observable in the debugger
				via->timer_count[0] = (uint16_t)via->registers[6] | ((uint16_t)value << 8);
				via->timer_loaded[0] = true;
				via->timer_running[0] = true;
			}
			break;
		case 9: // T2H
			via->registers[13] &= ~0x20;
			via->timer_count[1] = (uint16_t)via->registers[8] | ((uint16_t)value << 8);
			via->timer_loaded[1] = true;
			via->timer_running[1] = true;
			break;
		case 10: // SR
			via->registers[13] &= ~0x04;
			via->registers[10] = value;
			break;
		case 13: // IFR
			via->registers[13] &= ~(value & 0x7f);
			break;
		case 14: // IER
			if (value & 0x80) {
				via->registers[14] |= value & 0x7f;
			} else {
				via->registers[14] &= ~value & 0x7f;
			}
			break;
		default:
			via->registers[reg] = value;
	}
	via->irq_changed = started_with_irq != via_irq(via);
}

static void
via_step(via_t *via, uint32_t clocks)
{
	if (clocks == 0) return;
	bool started_with_irq = via_irq(via);

	// TODO there's currently no timestamp mechanism to mark exact transition
	// times, since there's currently no peripherals that require those
	uint8_t acr = via->registers[11];
	uint8_t ifr = via->registers[13];
	// handle timers

	// cnt (and reload, below) is really 16-bits, but we're doing 32-bit math and comparisons with
	// clocks/tclk. only the low 16-bits will be stored, and 16-bit rollover is the normal timer
	// behavior
	uint32_t cnt, tclk;

	// counter always update even if it's not "running"
	cnt = via->timer_count[0];
	tclk = clocks;
	uint32_t irq_tick = 0; // based on decreasing tclk, larger means happened earlier
	while (tclk > 0) {
		bool irq = false;
		if (via->timer_loaded[0]) {
			// Timer 1 was just loaded manually, or needs to be automatically reloaded

			uint32_t reload = (uint32_t)via->registers[6] | ((uint32_t)via->registers[7] << 8);
			tclk--; // load takes a cycle (even when the last cycle was a manual load)

			// enough ticks left to pass 0
			if (tclk > reload) {
				irq = true;
				if (irq_tick < tclk - reload - 1) irq_tick = tclk - reload - 1;
			}

			// if the remaining number of ticks is at least one full wrap around, we can fast forward.
			// reload + 2 cycles is enough to count down to 0, then 0xffff, then another reload
			tclk %= reload + 2;

			// if tclk <= reload we won't roll over to 0xffff, so clear the timer loaded
			// flag. Otherwise, leave it set because the next cycle will be the next reload.
			if (tclk <= reload) via->timer_loaded[0] = false;
			cnt = reload - tclk;
			tclk = 0;
		}
		else if (cnt < tclk) {
			irq = true;
			tclk -= cnt + 1; // consume enough cycles to roll over to 0xffff
			if (irq_tick < tclk) irq_tick = tclk;
			cnt = 0xffff; // 0xffff is observable for one cycle before reload
			via->timer_loaded[0] = true; // mark for reload next cycle
			// NB Timer 1 always reloads from the latch, even in one-shot
			// mode. one-shot vs continuous only changes the interrupt frequency
		}
		else {
			// this step does not pass 0
			cnt -= tclk;
			tclk = 0;
		}
		if (via->timer_running[0] && irq) {
			ifr |= 0x40; // set timer 1 interrupt flag
			via->timer_running[0] = acr & 0x40; // still running if bit 6 is high (continuous mode)
		}
	}
	via->timer_count[0] = (uint16_t)cnt;

	cnt = via->timer_count[1];
	// ignore pb6 pulse mode
	tclk = clocks;
	if (via->timer_loaded[1]) {
		// Timer 2 was just manually loaded
		via->timer_loaded[1] = false;
		tclk--; // loaded value persists one cycle
	}
	if (via->timer_running[1] && cnt < tclk) {
		ifr |= 0x20; // set timer 2 interrupt flag
		via->timer_running[1] = false; // timer 2 is one shot only
		if (irq_tick < tclk - cnt - 1) irq_tick = tclk - cnt - 1;
	}
	// Timer 2 always continues past 0xffff
	cnt -= tclk;
	via->timer_count[1] = (uint16_t)cnt;

	// TODO Cxx pin and shift register handling
	via->registers[13] = ifr;
	// if the earliest irq change was on the last tick, then set irq_changed, otherwise clear it
	via->irq_changed = started_with_irq != via_irq(via) && irq_tick == 0;
}

//
// VIA#1
//
// PA0: I2CDATA   I2C DATA
// PA1: I2CCLK    I2C CLK
// PA2: NESLATCH  NES LATCH (for all controllers)
// PA3: NESCLK    NES CLK   (for all controllers)
// PA4: NESDAT3   NES DATA  (controller 3)
// PA5: NESDAT2   NES DATA  (controller 2)
// PA6: NESDAT1   NES DATA  (controller 1)
// PA7: NESDAT0   NES DATA  (controller 0)
// PB0: -         Unused
// PB1: -         Unused
// PB2: -         Unused
// PB3: IECATTO   Serial ATN  out
// PB4: IECCLKO   Serial CLK  out
// PB5: IECDATAO  Serial DATA out
// PB6: IECCLKI   Serial CLK  in
// PB7: IECDATAI  Serial DATA in
// CA1: -         Unused
// CA2: -         Unused
// CB1: IECSRQ
// CB2: -         Unused

void
via1_init()
{
	via_init(&via[0]);
	i2c_port.clk_in = 1;
	serial_port.in.atn = 0;
	serial_port.in.clk = 0;
	serial_port.in.data = 0;
	serial_port.out.clk = 1;
	serial_port.out.data = 1;
}

uint8_t
via1_read(uint8_t reg, bool debug)
{
	// DDR=0 (input)  -> take input bit
	// DDR=1 (output) -> take output bit
	// For now, just assume that I2C peripherals always drive all lines and VIA
	// overrides them with their input values based on current DDR bits
	switch (reg) {
		case 0: // PB
			if (!debug) via_clear_prb_irqs(&via[0]);
			if (via[0].registers[11] & 2) {
				// TODO latching mechanism (requires IEC implementation)
				return 0;
			} else {
				return
					(~via[0].registers[2] & (
						(serial_port_read_clk() << 6) |
						(serial_port_read_data() << 7)
					)) |
					(via[0].registers[2] & (
						(serial_port.in.atn << 3) |
						((!serial_port.in.clk) << 4) |
						((!serial_port.in.data) << 5)
					));
			}
			
		case 1: // PA
		case 15:
			i2c_step();
			if (!debug) via_clear_pra_irqs(&via[0]);
			if (via[0].registers[11] & 1) {
				// CA1 is currently not connected to anything (?)
				return 0;
			} else {
				return (~via[0].registers[3] & i2c_port.data_out) |					//I2C Data: PA0=1 if DDR bit is 0 (input) and data_out is 1; usage of data_out and data_in is a bit confusing...
					(via[0].registers[3] & i2c_port.data_in) |						//I2C Data: PA0=1 if DDR bit is 1 (output) and data_in is 1
					(~via[0].registers[3] & I2C_CLK_MASK ) |						//I2C Clock: PA1=1 if DDR bit is 0 (input), simulating an input pull-up
					(via[0].registers[3] & i2c_port.clk_in) |						//I2C Clock: PA1=1 if DDR bit is 1 (output) and clk_in is 1, simulating a pin driven by the VIA 
					Joystick_data;
			}

		default:
			return via_read(&via[0], reg, debug);
	}
}

void
via1_write(uint8_t reg, uint8_t value)
{
	via_write(&via[0], reg, value);
	if (reg == 0 || reg == 2) {
		// PB
		const uint8_t pb = via[0].registers[0] | ~via[0].registers[2];
		serial_port.in.atn = (pb & SERIAL_ATNIN_MASK) != 0;
		serial_port.in.clk = (pb & SERIAL_CLOCKIN_MASK) == 0;
		serial_port.in.data = (pb & SERIAL_DATAIN_MASK) == 0;

	} else if (reg == 1 || reg == 3) {
		i2c_step();
		// PA
		const uint8_t pa = via[0].registers[1] | ~via[0].registers[3];
		i2c_port.data_in = pa & I2C_DATA_MASK;										//Sets data_in = 1 if the corresponding DDR bit is 0 (input), simulates a pull-up
		i2c_port.clk_in = (pa & I2C_CLK_MASK) >> 1;									//Sets clk_in = 1 if pin is an input, simulates a pull-up
		joystick_set_latch(via[0].registers[1] & JOY_LATCH_MASK);
		joystick_set_clock(via[0].registers[1] & JOY_CLK_MASK);
	}
}

void
via1_step(unsigned clocks)
{
	via_step(&via[0], clocks);
}

bool
via1_irq()
{
	// Delay observable irq value by 1 cycle. I.e. if it changed this cycle, the status is the
	// opposite of the flags.
	return via[0].irq_changed != via_irq(&via[0]);
}

//
// VIA#2
//
// PA/PB: user port
// for now, just assume that all user ports are not connected
// and reads return output register (open bus behavior)


static bool attempt_peripheral_load = true;
static LIBRARY_TYPE user_peripheral_dl = NULL;
static user_port_init_t user_port_init = NULL;

static user_port_t user_port;

static char const *user_port_last_error = "OK";

static void
user_port_set_error(char const *err)
{
	static char last_error_buf[256];
	if (err) {
		strncpy(last_error_buf, err, sizeof(last_error_buf)-1);
		user_port_last_error = last_error_buf;
	} else {
		user_port_last_error = "OK";
	}
}

void
via2_init(char const *user_peripheral_plugin_path)
{
	via_init(&via[1]);
	if (attempt_peripheral_load && user_peripheral_plugin_path) {
		attempt_peripheral_load = false;
		user_peripheral_dl = LOAD_LIBRARY(user_peripheral_plugin_path);
		if (user_peripheral_dl) {
			user_port_init = GET_FUNCTION(user_peripheral_dl, "x16_user_port_init");
		}
		if (user_peripheral_dl == NULL || user_port_init == NULL) {
			fprintf(stderr, "failed to load user peripheral %s:\n\t%s\n",
			       user_peripheral_plugin_path, LIBRARY_ERROR());
			fprintf(stderr, "continuing with empty user port.\n");
			if (user_peripheral_dl) CLOSE_LIBRARY(user_peripheral_dl);
		}
	}
	// TODO Do we really want to reset the user peripherals every time?
	if (user_port_init) {
		if (user_port.cleanup) user_port.cleanup(false, user_port.userdata);
		bool error = false;
		user_port_init_args_t init_args = {
			.api_version = X16_USER_PORT_API_VERSION,
			.set_error = user_port_set_error,
		};
		if (user_port_init(&init_args, &user_port) < 0) {
			fprintf(stderr, "error initializing user peripheral: %s\n", user_port_last_error);
			error = true;
		}
		else if (user_port.api_version != X16_USER_PORT_API_VERSION) {
			fprintf(stderr, "user peripheral version mismatch: expected: %d, got: %d\n",
					X16_USER_PORT_API_VERSION, user_port.api_version);
			error = true;
		}
		if (error) {
			user_port_init = NULL;
			memset(&user_port, 0, sizeof(user_port));
		}
	}
}

uint8_t
via2_read(uint8_t reg, bool debug)
{
	uint8_t regval = via_read(&via[1], reg, debug);
	if (user_port.read) {
		switch (reg) {
			case 0: {
				uint8_t mask = user_port.connected_pins >> 8; // PB is 2nd byte
				if (mask) {
					uint8_t user_pins = user_port.read(user_port.userdata) >> 8;
					// PB only returns pin values on inputs
					mask &= ~via[1].registers[2];
					return (regval & ~mask) | (user_pins & mask);
				}
				break;
			}
			case 1:
			case 15: {
				uint8_t mask = user_port.connected_pins; // PA is 1st byte
				if (mask) {
					uint8_t user_pins = user_port.read(user_port.userdata);
					// Port A always returns pin values on a read, even on output pins
					return (regval & ~mask) | (user_pins & mask);
				}
				break;
			}
		}
	}
	return regval;
}

void
via2_write(uint8_t reg, uint8_t value)
{
	via_write(&via[1], reg, value);
	switch (reg) {
		case 0:
		case 1:
		case 2:
		case 3:
		case 15: {
			if (user_port.write) {
				user_pin_t pa = via[1].registers[1] & via[1].registers[3];
				user_pin_t pb = via[1].registers[0] & via[1].registers[2];
				user_pin_t pins = (pa | (pb << 8)) & user_port.connected_pins;
				user_port.write(pins, user_port.userdata);
			}
			break;
		}
	}
}

void
via2_step(unsigned clocks)
{
 	via_step(&via[1], clocks);
	if (user_port.step) {
		user_pin_t pins = user_port.step((double)clocks * 1000.0 / MHZ, user_port.userdata);
		// TODO CA2/CB2
		if (user_port.connected_pins & CA1_PIN) {
			uint8_t new_ca1 = pins & CA1_PIN ? CA1 : 0;
			if (new_ca1 != (via[1].cacb & CA1)) {
				bool ca1_positive_active_edge = via[1].registers[12] & 0x01;
				if ((ca1_positive_active_edge && new_ca1) || (!ca1_positive_active_edge && !new_ca1))
					via[1].registers[13] |= 0x02;
			}
			via[1].cacb &= ~CA1;
			via[1].cacb |= new_ca1;
		}
		// CB1 shares a user pin with PB6, so only check if it's an input
		if ((user_port.connected_pins & CB1_PIN) && !(via[1].registers[2] & 0x40)) {
			uint8_t new_cb1 = pins & CB1_PIN ? CB1 : 0;
			if (new_cb1 != (via[1].cacb & CB1)) {
				bool cb1_positive_active_edge = via[1].registers[12] & 0x10;
				if ((cb1_positive_active_edge && new_cb1) || (!cb1_positive_active_edge && !new_cb1))
					via[1].registers[13] |= 0x10;
			}
			via[1].cacb &= ~CB1;
			via[1].cacb |= new_cb1;
		}

		// We could update input pin values here, but it doesn't really matter unless they
		// fire interrupts. The state of the pins is invisible until the cpu invokes
		// [via2_read].
	}
}

bool
via2_irq()
{
	// Delay observable irq value by 1 cycle. I.e. if it changed this cycle, the status is the
	// opposite of the flags.
	return via[1].irq_changed != via_irq(&via[1]);
}

void
via2_shutdown()
{
	if (user_peripheral_dl) {
		if (user_port.cleanup) user_port.cleanup(true, user_port.userdata);
		user_port_init = NULL;
		CLOSE_LIBRARY(user_peripheral_dl);
		user_peripheral_dl = NULL;
	}
}
