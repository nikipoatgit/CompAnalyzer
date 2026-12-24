/*
 * liquidcrystal_i2c.h - 16x2 HD44780 character LCD behind a PCF8574
 *
 * Drawing goes to a RAM frame buffer and returns at once. lcd_update(), called
 * from the main loop, sends only the characters that changed, a few per call.
 * So a screen can simply be cleared and redrawn completely each time: there is
 * no flicker, no stale character and no long bus traffic.
 *
 * PCF8574 pins: P0 RS, P1 RW, P2 EN, P3 backlight, P4..P7 D4..D7.
 * Portable: only needs hal_i2c_write() and hal_delay_ms().
 */
#ifndef LIQUIDCRYSTAL_I2C_H_
#define LIQUIDCRYSTAL_I2C_H_

#include <stdbool.h>
#include <stdint.h>

#define LCD_ROWS 2u
#define LCD_COLS 16u
#define LCD_RETRY_MS 1000u /* between attempts to find a missing display */
#define LCD_RESYNC_MS 5000u /* between automatic calls of lcd_resync() */

/* Power-up initialisation. If no display answers, lcd_update() keeps trying in
 * the background, so the result may be ignored. */
bool lcd_init(uint8_t i2c_addr);
bool lcd_is_online(void);

/* ---- drawing: RAM only ---- */
void lcd_clear(void);
void lcd_set_cursor(uint8_t row, uint8_t col);
/* Text running past the end of the row is cut off, it never wraps. */
void lcd_write_char(char ch);
void lcd_write_string(const char *str);

/* ---- bus access ---- */
/* Send up to LCD_CHARS_PER_UPDATE changed characters (about 3 ms at 100 kHz).*/
#define LCD_CHARS_PER_UPDATE 4u
void lcd_update(uint32_t now);
/* Re-synchronise the 4-bit interface and resend everything. Repairs a display
 * garbled by electrical noise or a power dip. Blocks for about 12 ms, does not
 * flicker. lcd_update() does this regularly by itself. */
void lcd_resync(void);
void lcd_set_backlight(bool on);

#endif /* LIQUIDCRYSTAL_I2C_H_ */
