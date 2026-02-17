#ifndef LIQUIDCRYSTAL_H
#define LIQUIDCRYSTAL_H

#include "stm32f4xx_hal.h"
#include <stdint.h>

#define LIQUIDCRYSTAL_I2C_ADDR 0x20  // Common PCF8574 I2C LCD address (verify yours)

/*
PCF8574 Pin Mapping to HD44780 LCD:
P0 -> RS  (Register Select)
P1 -> RW  (Read/Write - typically tied to GND via PCF8574)
P2 -> EN  (Enable)
P3 -> Backlight control
P4 -> D4
P5 -> D5
P6 -> D6
P7 -> D7
*/

// Bit definitions for PCF8574
#define LCD_RS    0x01  // P0 - Register Select (0=Command, 1=Data)
#define LCD_RW    0x02  // P1 - Read/Write (0=Write, 1=Read)
#define LCD_EN    0x04  // P2 - Enable
#define LCD_BL    0x08  // P3 - Backlight (1=ON, 0=OFF)

// LCD Commands
#define LCD_CLEARDISPLAY   0x01
#define LCD_RETURNHOME     0x02
#define LCD_ENTRYMODESET   0x04
#define LCD_DISPLAYCONTROL 0x08
#define LCD_CURSORSHIFT    0x10
#define LCD_FUNCTIONSET    0x20
#define LCD_SETCGRAMADDR   0x40
#define LCD_SETDDRAMADDR   0x80

// Flags for display entry mode
#define LCD_ENTRYRIGHT          0x00
#define LCD_ENTRYLEFT           0x02
#define LCD_ENTRYSHIFTINCREMENT 0x01
#define LCD_ENTRYSHIFTDECREMENT 0x00

// Flags for display on/off control
#define LCD_DISPLAYON  0x04
#define LCD_DISPLAYOFF 0x00
#define LCD_CURSORON   0x02
#define LCD_CURSOROFF  0x00
#define LCD_BLINKON    0x01
#define LCD_BLINKOFF   0x00

// Flags for function set
#define LCD_8BITMODE 0x10
#define LCD_4BITMODE 0x00
#define LCD_2LINE    0x08
#define LCD_1LINE    0x00
#define LCD_5x10DOTS 0x04
#define LCD_5x8DOTS  0x00

// Function prototypes
void lcdInit(I2C_HandleTypeDef *hi2c);
void clearDisplay(void);
void returnHome(void);
void cursorBlinkingEnable(void);
void cursorBlinkingDisable(void);
void displayOn(void);
void displayOff(void);
void setCursor(uint8_t row, uint8_t col);
void writeChar(uint8_t lcdchar);
void writeString(const char *str);
void backlightOn(void);
void backlightOff(void);

#endif
