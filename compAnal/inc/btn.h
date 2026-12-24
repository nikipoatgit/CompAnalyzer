/*
 * btn.h - debouncing and short / long / repeat detection
 *
 *  Created on: Feb 7, 2026
 *      Author: nikhi
 */
#ifndef INC_BTN_H_
#define INC_BTN_H_

#include <stdbool.h>
#include <stdint.h>
#include "hal.h"

typedef enum {
	BTN_EVENT_NONE = 0,
	BTN_EVENT_PRESS,   /* PLUS, MINUS, BACK: as soon as it is pressed */
	BTN_EVENT_REPEAT,  /* PLUS, MINUS: periodically while held */
	BTN_EVENT_SHORT,   /* OK: released before the long press time */
	BTN_EVENT_LONG     /* OK: held for the long press time */
} btn_event_type_t;

typedef struct {
	btn_event_type_t type;
	hal_button_t button;
	uint32_t held_ms;
} btn_event_t;

void btn_init(void);

/* Call every main-loop pass. Returns true and fills *event if something
 * happened. At most one event per call, so call it until it returns false. */
bool btn_poll(uint32_t now, btn_event_t *event);

#endif /* INC_BTN_H_ */
