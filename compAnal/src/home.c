/*
 * home.c - main menu
 *
 *  Created on: Feb 9, 2026
 *      Author: nikhi
 */
#include "home.h"

enum { ITEM_BAT = 0, ITEM_CAP, ITEM_IND, ITEM_FREQ, ITEM_COUNT };

static uint8_t s_cursor;

static void home_event(const btn_event_t *event, uint32_t now)
{
	static const screen_id_t targets[ITEM_COUNT] = {
		[ITEM_BAT] = SCR_BAT,
		[ITEM_CAP] = SCR_CAP,
		[ITEM_IND] = SCR_IND,
		[ITEM_FREQ] = SCR_FREQ,
	};

	if (ui_is_ok(event)) {
		ui_goto(targets[s_cursor], now);
	} else {
		s_cursor = ui_cycle(s_cursor, ITEM_COUNT, ui_direction(event));
	}
}

static void home_draw(void)
{
	lcd_set_cursor(0, 0);
	ui_draw_item("BAT", s_cursor == ITEM_BAT, false);
	lcd_set_cursor(0, 11);
	ui_draw_item("CAP", s_cursor == ITEM_CAP, false);
	lcd_set_cursor(1, 0);
	ui_draw_item("IND", s_cursor == ITEM_IND, false);
	lcd_set_cursor(1, 11);
	ui_draw_item("FREQ", s_cursor == ITEM_FREQ, false);
}

const screen_t home_screen = {
	.event = home_event,
	.draw = home_draw,
};
