/*
 * liquidcrystal_i2c.c - 16x2 HD44780 character LCD behind a PCF8574
 */
#include "liquidcrystal_i2c.h"

#include <string.h>
#include "hal.h"

/* PCF8574 output bits */
#define PIN_RS 0x01u /* 0 = command, 1 = data */
#define PIN_EN 0x04u /* data is latched on the falling edge */
#define PIN_BL 0x08u

/* HD44780 commands */
#define CMD_CLEAR 0x01u
#define CMD_HOME 0x02u
#define CMD_ENTRY_INCREMENT 0x06u
#define CMD_DISPLAY_ON 0x0Cu /* cursor and blink off */
#define CMD_FUNCTION_4BIT_2LINE 0x28u
#define CMD_SET_DDRAM 0x80u

/* Each nibble takes three bus bytes (set up, EN high, EN low), so a full LCD
 * byte is six. At the 100 kHz of a PCF8574 one bus byte lasts 90 us, which
 * already exceeds the 37 us execution time: no extra delay is needed. */
#define BUS_BYTES_PER_LCD_BYTE 6u

static uint8_t s_addr;
static uint8_t s_backlight = PIN_BL;
static bool s_online;
static uint32_t s_retry_tick;
static uint32_t s_resync_tick;

static char s_frame[LCD_ROWS][LCD_COLS]; /* what should be visible */
static char s_shown[LCD_ROWS][LCD_COLS]; /* what the display holds, 0 = unknown */
static uint8_t s_row;
static uint8_t s_col;

static bool bus_write(const uint8_t *data, size_t len)
{
	if (hal_i2c_write(s_addr, data, len) != HAL_STATUS_OK) {
		s_online = false;
		return false;
	}
	return true;
}

static size_t encode_nibble(uint8_t *out, uint8_t high_nibble, uint8_t rs)
{
	uint8_t data = (uint8_t)((high_nibble & 0xF0u) | rs | s_backlight);

	out[0] = data;
	out[1] = (uint8_t)(data | PIN_EN);
	out[2] = data;
	return 3;
}

static size_t encode_byte(uint8_t *out, uint8_t value, uint8_t rs)
{
	size_t len = encode_nibble(out, value, rs);

	return len + encode_nibble(out + len, (uint8_t)(value << 4), rs);
}

static bool send_nibble(uint8_t high_nibble)
{
	uint8_t bytes[3];

	return bus_write(bytes, encode_nibble(bytes, high_nibble, 0));
}

static bool send_command(uint8_t command)
{
	uint8_t bytes[BUS_BYTES_PER_LCD_BYTE];

	return bus_write(bytes, encode_byte(bytes, command, 0));
}

/* Works from any state: 8-bit, 4-bit, or half way through a byte. */
static bool enter_4bit_mode(void)
{
	if (!send_nibble(0x30)) {
		return false;
	}
	hal_delay_ms(5);
	if (!send_nibble(0x30)) {
		return false;
	}
	hal_delay_ms(1);
	if (!send_nibble(0x30)) {
		return false;
	}
	hal_delay_ms(1);
	return send_nibble(0x20)
			&& send_command(CMD_FUNCTION_4BIT_2LINE)
			&& send_command(CMD_DISPLAY_ON)
			&& send_command(CMD_ENTRY_INCREMENT);
}

static bool connect(void)
{
	/* Probe first so that a missing display costs almost no time. */
	if (!bus_write(&s_backlight, 1)) {
		return false;
	}
	hal_delay_ms(50); /* the controller needs 40 ms after power-up */
	if (!enter_4bit_mode() || !send_command(CMD_CLEAR)) {
		return false;
	}
	hal_delay_ms(2);
	memset(s_shown, ' ', sizeof s_shown);
	s_resync_tick = hal_millis();
	s_online = true;
	return true;
}

bool lcd_init(uint8_t i2c_addr)
{
	s_addr = i2c_addr;
	s_backlight = PIN_BL;
	s_online = false;
	lcd_clear();
	s_retry_tick = hal_millis();
	return connect();
}

bool lcd_is_online(void)
{
	return s_online;
}

void lcd_clear(void)
{
	memset(s_frame, ' ', sizeof s_frame);
	s_row = 0;
	s_col = 0;
}

void lcd_set_cursor(uint8_t row, uint8_t col)
{
	s_row = (row < LCD_ROWS) ? row : (uint8_t)(LCD_ROWS - 1u);
	s_col = (col < LCD_COLS) ? col : (uint8_t)(LCD_COLS - 1u);
}

void lcd_write_char(char ch)
{
	if (s_col < LCD_COLS) {
		s_frame[s_row][s_col++] = (ch != '\0') ? ch : ' ';
	}
}

void lcd_write_string(const char *str)
{
	while (*str != '\0') {
		lcd_write_char(*str++);
	}
}

/* Send one run of adjacent changed characters. False if there was none. */
static bool send_changes(void)
{
	uint8_t bytes[(1u + LCD_CHARS_PER_UPDATE) * BUS_BYTES_PER_LCD_BYTE];

	for (uint8_t row = 0; row < LCD_ROWS; row++) {
		for (uint8_t col = 0; col < LCD_COLS; col++) {
			if (s_frame[row][col] == s_shown[row][col]) {
				continue;
			}

			uint8_t count = 0;
			size_t len = encode_byte(bytes,
					(uint8_t)(CMD_SET_DDRAM | (row * 0x40u + col)), 0);

			while (count < LCD_CHARS_PER_UPDATE && col + count < LCD_COLS
					&& s_frame[row][col + count] != s_shown[row][col + count]) {
				len += encode_byte(bytes + len,
						(uint8_t)s_frame[row][col + count], PIN_RS);
				count++;
			}
			if (bus_write(bytes, len)) {
				memcpy(&s_shown[row][col], &s_frame[row][col], count);
			}
			return true;
		}
	}
	return false;
}

void lcd_update(uint32_t now)
{
	if (s_online) {
		/* A static text would never reveal that the display was unplugged or
		 * lost its power for a moment, so refresh it in idle passes. */
		if (!send_changes() && now - s_resync_tick >= LCD_RESYNC_MS) {
			s_resync_tick = now;
			lcd_resync();
		}
		if (!s_online) {
			s_retry_tick = now;
		}
	} else if (now - s_retry_tick >= LCD_RETRY_MS) {
		(void)connect();
		s_retry_tick = hal_millis();
	}
}

void lcd_resync(void)
{
	/* "Home" also undoes a display shift; it keeps the text. */
	if (s_online && enter_4bit_mode() && send_command(CMD_HOME)) {
		hal_delay_ms(2);
		memset(s_shown, 0, sizeof s_shown);
	}
}

void lcd_set_backlight(bool on)
{
	s_backlight = on ? PIN_BL : 0u;
	if (s_online) {
		(void)bus_write(&s_backlight, 1);
	}
}
