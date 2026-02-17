#include "liquidcrystal_i2c.h"

// Private variables
static I2C_HandleTypeDef *lcd_i2c;
static uint8_t backlight_state = LCD_BL;  // Backlight ON by default

// Private function to send byte to PCF8574
static void lcd_i2c_write(uint8_t data) {
	HAL_I2C_Master_Transmit(lcd_i2c, LIQUIDCRYSTAL_I2C_ADDR << 1, &data, 1,
			100);
}

// Send enable pulse
static void lcd_pulse_enable(uint8_t data) {
	lcd_i2c_write(data | LCD_EN | backlight_state);
	HAL_Delay(1);  // Enable pulse must be >450ns
	lcd_i2c_write(data & ~LCD_EN | backlight_state);
	HAL_Delay(1);  // Commands need >37us to settle
}

// Send 4 bits to LCD
static void lcd_write_4bits(uint8_t value) {
	uint8_t data = (value & 0xF0) | backlight_state;
	lcd_pulse_enable(data);
}

// Send byte in 4-bit mode (send high nibble, then low nibble)
static void lcd_send_byte(uint8_t value, uint8_t mode) {
	uint8_t high_nibble = value & 0xF0;
	uint8_t low_nibble = (value << 4) & 0xF0;

	// Send high nibble
	lcd_pulse_enable(high_nibble | mode | backlight_state);

	// Send low nibble
	lcd_pulse_enable(low_nibble | mode | backlight_state);
}

// Send command to LCD
static void lcd_command(uint8_t cmd) {
	lcd_send_byte(cmd, 0);  // RS = 0 for command
}

// Send data to LCD
static void lcd_data(uint8_t data) {
	lcd_send_byte(data, LCD_RS);  // RS = 1 for data
}

/**
 * @brief Initialize LCD in 4-bit mode
 * @param hi2c Pointer to I2C handle
 */
void lcdInit(I2C_HandleTypeDef *hi2c) {
	lcd_i2c = hi2c;

	// Wait for LCD to power up
	HAL_Delay(50);

	// Start in 8-bit mode
	lcd_write_4bits(0x30);
	HAL_Delay(5);

	lcd_write_4bits(0x30);
	HAL_Delay(1);

	lcd_write_4bits(0x30);
	HAL_Delay(1);

	// Switch to 4-bit mode
	lcd_write_4bits(0x20);
	HAL_Delay(1);

	// Function set: 4-bit mode, 2 lines, 5x8 font
	lcd_command(LCD_FUNCTIONSET | LCD_4BITMODE | LCD_2LINE | LCD_5x8DOTS);

	// Display control: display on, cursor off, blink off
	lcd_command(
			LCD_DISPLAYCONTROL | LCD_DISPLAYON | LCD_CURSOROFF | LCD_BLINKOFF);

	// Clear display
	clearDisplay();

	// Entry mode: increment cursor, no shift
	lcd_command(LCD_ENTRYMODESET | LCD_ENTRYLEFT | LCD_ENTRYSHIFTDECREMENT);

	HAL_Delay(2);
}

/**
 * @brief Clear the display
 */
void clearDisplay(void) {
	lcd_command(LCD_CLEARDISPLAY);
	HAL_Delay(2);  // Clear command takes longer
}

/**
 * @brief Return cursor to home position
 */
void returnHome(void) {
	lcd_command(LCD_RETURNHOME);
	HAL_Delay(2);  // Home command takes longer
}

/**
 * @brief Enable cursor blinking
 */
void cursorBlinkingEnable(void) {
	lcd_command(
			LCD_DISPLAYCONTROL | LCD_DISPLAYON | LCD_CURSORON | LCD_BLINKON);
}

/**
 * @brief Disable cursor blinking
 */
void cursorBlinkingDisable(void) {
	lcd_command(
			LCD_DISPLAYCONTROL | LCD_DISPLAYON | LCD_CURSOROFF | LCD_BLINKOFF);
}

/**
 * @brief Turn display on
 */
void displayOn(void) {
	lcd_command(
			LCD_DISPLAYCONTROL | LCD_DISPLAYON | LCD_CURSOROFF | LCD_BLINKOFF);
}

/**
 * @brief Turn display off
 */
void displayOff(void) {
	lcd_command(
			LCD_DISPLAYCONTROL | LCD_DISPLAYOFF | LCD_CURSOROFF | LCD_BLINKOFF);
}

/**
 * @brief Set cursor position
 * @param row Row number (0 or 1 for 16x2 LCD)
 * @param col Column number (0-15 for 16x2 LCD)
 */
void setCursor(uint8_t row, uint8_t col) {
	// Row offsets for 16x2 LCD
	// Row 0: 0x00-0x0F
	// Row 1: 0x40-0x4F
	uint8_t row_offsets[] = { 0x00, 0x40 };

	if (row > 1) {
		row = 1;  // Clamp to valid row
	}

	if (col > 15) {
		col = 15;  // Clamp to valid column
	}

	lcd_command(LCD_SETDDRAMADDR | (col + row_offsets[row]));
}

/**
 * @brief Write a single character to LCD
 * @param lcdchar Character to write
 */
void writeChar(uint8_t lcdchar) {
	lcd_data(lcdchar);
}

/**
 * @brief Write a string to LCD
 * @param str Null-terminated string to write
 */
void writeString(const char *str) {
	while (*str) {
		lcd_data(*str++);
	}
}

/**
 * @brief Turn backlight on
 */
void backlightOn(void) {
	backlight_state = LCD_BL;
	lcd_i2c_write(backlight_state);
}

/**
 * @brief Turn backlight off
 */
void backlightOff(void) {
	backlight_state = 0;
	lcd_i2c_write(backlight_state);
}

