/*
 * ui.h - screen framework: navigation, event dispatch, redraw timing
 *
 *  Created on: Feb 7, 2026
 *      Author: nikhi
 */
#ifndef INC_UI_H_
#define INC_UI_H_

#include <stdbool.h>
#include <stdint.h>
#include "btn.h"
#include "liquidcrystal_i2c.h"

typedef enum {
	SCR_HOME = 0,
	SCR_BAT,
	SCR_BAT_SETUP,
	SCR_BAT_RUN,
	SCR_CHG_SETUP,
	SCR_CHG_RUN,
	SCR_CAP,
	SCR_IND,
	SCR_FREQ,
	SCR_COUNT
} screen_id_t;

/*
 * A screen is a table of functions; any of them may be NULL. To add a screen,
 * write its table, extend screen_id_t and s_screens[] in ui.c.
 */
typedef struct {
	void (*enter)(uint32_t now);
	void (*leave)(uint32_t now); /* always runs: switch hardware off here */
	void (*event)(const btn_event_t *event, uint32_t now);
	void (*tick)(uint32_t now);  /* every main-loop pass, keep it short */
	void (*draw)(void);          /* the frame buffer has just been cleared */
} screen_t;

void ui_init(uint32_t now);
void ui_tick(uint32_t now);
void ui_goto(screen_id_t screen, uint32_t now);

/* ---- helpers for screens ---- */

/* +1 for PLUS, -1 for MINUS (press or repeat), 0 for anything else. */
int8_t ui_direction(const btn_event_t *event);
bool ui_is_back(const btn_event_t *event);
/* PLUS or MINUS pressed; holding does not repeat. */
bool ui_is_page_flip(const btn_event_t *event);
bool ui_is_ok(const btn_event_t *event);
/* Move a menu cursor, wrapping around at both ends. */
uint8_t ui_cycle(uint8_t index, uint8_t count, int8_t direction);
/* Label followed by the '<' cursor if selected; it blinks while editing. */
void ui_draw_item(const char *label, bool selected, bool editing);
/* Fixed-point number, see util_format_fixed(). */
void ui_write_number(uint32_t value, uint8_t int_digits, uint8_t decimals);
void ui_draw_setting(uint32_t value, uint8_t int_digits, uint8_t decimals,
		bool selected, bool editing);
/* Change *value by a PLUS / MINUS event. The step grows while the button is
 * held, and the value stops at the limits instead of wrapping around. */
void ui_edit_value(uint16_t *value, const btn_event_t *event, uint16_t min,
		uint16_t max);
void ui_draw_rows(const char *row0, const char *row1);

#endif /* INC_UI_H_ */
