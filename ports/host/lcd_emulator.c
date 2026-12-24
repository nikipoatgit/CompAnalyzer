/*
 * lcd_emulator.c - 16x2 HD44780 behind a PCF8574, seen from the I2C bus
 */
#include "lcd_emulator.h"

#include <stdio.h>
#include <string.h>

#define PIN_RS 0x01u
#define PIN_RW 0x02u
#define PIN_EN 0x04u
#define PIN_BL 0x08u
#define BUS_PINS (0xF0u | PIN_RS | PIN_RW) /* must be stable around EN edges */

#define POWER_UP_US 40000u
#define EXEC_US 37u
#define EXEC_CLEAR_US 1520u
#define EXEC_FIRST_INIT_US 4100u
#define EXEC_SECOND_INIT_US 100u

#define ROW2 0x40u
#define LINE_LEN 40u

static struct {
	uint8_t port;
	bool port_written; /* false: outputs still at the power-up value 0xFF */
	uint64_t busy_until_us;
	const char *busy_with;
	unsigned init_steps; /* 8-bit function sets seen since power-up */

	bool four_bit;
	bool have_high;
	uint8_t high;
	bool two_lines;
	bool display_on;
	bool increment;
	bool shift_on_write;
	bool to_cgram;
	uint8_t address;
	unsigned shift; /* display window, 0..39 */
	uint8_t ddram[128];

	uint32_t clears;
	uint32_t drop_skip;
	uint32_t drop;
	uint32_t violations;
	char first_violation[128];
	char text[LCD_EMU_ROWS][LCD_EMU_COLS + 1];
} s;

static void violation(const char *what, uint64_t now_us)
{
	if (s.violations++ == 0) {
		snprintf(s.first_violation, sizeof s.first_violation,
				"%s (at %llu us)", what, (unsigned long long)now_us);
	}
}

static void set_busy(uint64_t now_us, uint32_t us, const char *what)
{
	s.busy_until_us = now_us + us;
	s.busy_with = what;
}

void lcd_emu_power_up(uint64_t now_us)
{
	memset(&s, 0, sizeof s);
	memset(s.ddram, ' ', sizeof s.ddram);
	s.port = 0xFF;
	s.increment = true;
	set_busy(now_us, POWER_UP_US, "EN raised within 40 ms after power-up");
}

static void step_address(bool up)
{
	uint8_t a = (uint8_t)((up ? s.address + 1u : s.address + 127u) & 0x7Fu);

	if (s.two_lines) {
		if (a == LINE_LEN) {
			a = ROW2;
		} else if (a == ROW2 + LINE_LEN) {
			a = 0;
		} else if (a == ROW2 - 1u) {
			a = LINE_LEN - 1u;
		} else if (a == 127u) {
			a = ROW2 + LINE_LEN - 1u;
		}
	} else if (a >= 2u * LINE_LEN) {
		a = up ? 0u : 2u * LINE_LEN - 1u;
	}
	s.address = a;
}

static void shift_display(bool right)
{
	s.shift = (s.shift + (right ? LINE_LEN - 1u : 1u)) % LINE_LEN;
}

static void function_set(uint8_t value, uint64_t now_us)
{
	s.four_bit = (value & 0x10u) == 0u;
	s.two_lines = (value & 0x08u) != 0u;
	if (s.four_bit) {
		return;
	}
	s.init_steps++;
	if (s.init_steps == 1) {
		set_busy(now_us, EXEC_FIRST_INIT_US,
				"EN raised within 4.1 ms after the first 0x3");
	} else if (s.init_steps == 2) {
		set_busy(now_us, EXEC_SECOND_INIT_US,
				"EN raised within 100 us after the second 0x3");
	}
}

static void execute_command(uint8_t value, uint64_t now_us)
{
	set_busy(now_us, EXEC_US, "EN raised within 37 us after a command");

	if ((value & 0x80u) != 0u) {
		s.address = value & 0x7Fu;
		s.to_cgram = false;
	} else if ((value & 0x40u) != 0u) {
		s.to_cgram = true;
	} else if ((value & 0x20u) != 0u) {
		function_set(value, now_us);
	} else if ((value & 0x10u) != 0u) {
		if ((value & 0x08u) != 0u) {
			shift_display((value & 0x04u) != 0u);
		} else {
			step_address((value & 0x04u) != 0u);
		}
	} else if ((value & 0x08u) != 0u) {
		s.display_on = (value & 0x04u) != 0u;
	} else if ((value & 0x04u) != 0u) {
		s.increment = (value & 0x02u) != 0u;
		s.shift_on_write = (value & 0x01u) != 0u;
	} else if (value != 0u) { /* clear or home */
		if (value == 0x01u) {
			memset(s.ddram, ' ', sizeof s.ddram);
			s.increment = true;
			s.clears++;
		}
		s.address = 0;
		s.shift = 0;
		s.to_cgram = false;
		set_busy(now_us, EXEC_CLEAR_US,
				"EN raised within 1.52 ms after clear / home");
	}
}

static void execute_data(uint8_t value, uint64_t now_us)
{
	set_busy(now_us, EXEC_US, "EN raised within 37 us after a character");
	if (s.to_cgram) {
		return;
	}
	s.ddram[s.address] = value;
	step_address(s.increment);
	if (s.shift_on_write) {
		shift_display(!s.increment);
	}
}

/* Falling edge of EN: the controller takes over D4..D7. */
static void latch(uint8_t pins, uint64_t now_us)
{
	uint8_t nibble = (uint8_t)(pins >> 4);
	uint8_t value;

	if (s.drop_skip > 0) {
		s.drop_skip--;
	} else if (s.drop > 0) {
		s.drop--;
		return;
	}
	if ((pins & PIN_RW) != 0u) {
		violation("EN pulse with RW high: a read cycle", now_us);
		return;
	}
	if (!s.four_bit) {
		value = (uint8_t)(nibble << 4); /* D0..D3 are not connected */
	} else if (!s.have_high) {
		s.high = nibble;
		s.have_high = true;
		return;
	} else {
		value = (uint8_t)((s.high << 4) | nibble);
	}
	s.have_high = false;

	if ((pins & PIN_RS) != 0u) {
		execute_data(value, now_us);
	} else {
		execute_command(value, now_us);
	}
}

void lcd_emu_write(uint8_t value, uint64_t now_us)
{
	uint8_t old = s.port;
	uint8_t changed = old ^ value;

	s.port = value;
	if (!s.port_written) {
		/* All outputs are high after power-up, RW included, so the first EN
		 * edge ends a read cycle. No driver can avoid it, and it does nothing. */
		s.port_written = true;
		if ((value & PIN_EN) != 0u) {
			violation("first byte leaves EN high", now_us);
		}
		return;
	}

	if ((old & value & PIN_EN) != 0u && (changed & BUS_PINS) != 0u) {
		violation("RS, RW or data changed while EN is high", now_us);
	}
	if ((changed & PIN_EN) == 0u) {
		return;
	}
	if ((changed & BUS_PINS) != 0u) {
		violation("RS, RW or data changed together with EN", now_us);
	}
	if ((value & PIN_EN) != 0u) {
		if (now_us < s.busy_until_us) {
			violation(s.busy_with, now_us);
		}
	} else {
		latch(old, now_us);
	}
}

const char *lcd_emu_row(int row)
{
	char *text = s.text[row];

	for (unsigned col = 0; col < LCD_EMU_COLS; col++) {
		uint8_t ch = ' ';

		if (s.display_on && (row == 0 || s.two_lines)) {
			ch = s.ddram[(unsigned)row * ROW2 + (col + s.shift) % LINE_LEN];
		}
		text[col] = (ch >= 0x20u && ch < 0x7Fu) ? (char)ch : '?';
	}
	text[LCD_EMU_COLS] = '\0';
	return text;
}

bool lcd_emu_display_on(void)
{
	return s.display_on;
}

bool lcd_emu_backlight(void)
{
	return (s.port & PIN_BL) != 0u;
}

bool lcd_emu_4bit_mode(void)
{
	return s.four_bit;
}

uint32_t lcd_emu_clear_count(void)
{
	return s.clears;
}

uint32_t lcd_emu_violations(void)
{
	return s.violations;
}

const char *lcd_emu_first_violation(void)
{
	return s.first_violation;
}

void lcd_emu_drop_nibbles(uint32_t skip, uint32_t count)
{
	s.drop_skip = skip;
	s.drop = count;
}
