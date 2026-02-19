/*
 * btn.h
 *
 *  Created on: Feb 7, 2026
 *      Author: nikhi
 */

#ifndef INC_BTN_H_
#define INC_BTN_H_

#include "main.h"

#define PLUS_BTN_PIN PLUS_Pin
#define MINUS_BTN_PIN MINUS_Pin
#define OK_BTN_PIN OK_Pin
#define BACK_BTN_PIN BACK_Pin

#define PLUS_GPIO_Port GPIOA
#define MINUS_GPIO_Port GPIOA
#define OK_GPIO_Port GPIOA
#define BACK_GPIO_Port GPIOA

#define DEBOUNCE_MS 10
#define LONG_PRESS_MS   800
#define REPEAT_MS 100
#define OK_LONG_MS 2000

typedef enum {
	BTN_PLUS = 0, BTN_MINUS = 1, BTN_OK = 2, BTN_BACK = 3, BTN_COUNT = 4
} btnState;

typedef struct {
	uint32_t pressTick;
	uint8_t pressed;
	uint8_t okEvent;
	uint8_t okIsLong;
} BtnState_t;

#define BTN_PLUS_READ()   (HAL_GPIO_ReadPin(PLUS_GPIO_Port,  PLUS_Pin)  == GPIO_PIN_RESET)
#define BTN_MINUS_READ()  (HAL_GPIO_ReadPin(MINUS_GPIO_Port, MINUS_Pin) == GPIO_PIN_RESET)
#define BTN_OK_READ()     (HAL_GPIO_ReadPin(OK_GPIO_Port,    OK_Pin)    == GPIO_PIN_RESET)
#define BTN_BACK_READ()   (HAL_GPIO_ReadPin(BACK_GPIO_Port,  BACK_Pin)  == GPIO_PIN_RESET)

#endif /* INC_BTN_H_ */
