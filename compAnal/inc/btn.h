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

#define BTN_GPIO_Port GPIOA

typedef enum {
	BTN_PLUS = 0, BTN_MINUS, BTN_OK, BTN_BACK
};

#define DEBOUNCE_MS 300

#define BTN_GPIO_PORT GPIOA;

#endif /* INC_BTN_H_ */
