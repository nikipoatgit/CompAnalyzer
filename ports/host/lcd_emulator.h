/*
 * lcd_emulator.h - 16x2 HD44780 behind a PCF8574, seen from the I2C bus
 *
 * Decodes every byte like the real chips and records protocol violations that
 * a real display might or might not forgive.
 */
#ifndef LCD_EMULATOR_H_
#define LCD_EMULATOR_H_

#include <stdbool.h>
#include <stdint.h>

#define LCD_EMU_ROWS 2
#define LCD_EMU_COLS 16

/* Power applied: 8-bit mode, display off, DDRAM blank, no violations. */
void lcd_emu_power_up(uint64_t now_us);
/* The PCF8574 outputs take this value at now_us. */
void lcd_emu_write(uint8_t value, uint64_t now_us);

/* Visible text, 16 characters and '\0'; blank while the display is off.
 * Valid until the next call for the same row. */
const char *lcd_emu_row(int row);
bool lcd_emu_display_on(void);
bool lcd_emu_backlight(void);
bool lcd_emu_4bit_mode(void);
uint32_t lcd_emu_clear_count(void); /* clear commands since power-up */

uint32_t lcd_emu_violations(void);
const char *lcd_emu_first_violation(void); /* "" if there was none */

/* Electrical noise: after skip more EN pulses the display misses count ones. */
void lcd_emu_drop_nibbles(uint32_t skip, uint32_t count);

#endif /* LCD_EMULATOR_H_ */
