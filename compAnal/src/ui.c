/*
 * ui.c - screen framework: navigation, event dispatch, redraw timing
 *
 *  Created on: Feb 7, 2026
 *      Author: nikhi
 */
#include "ui.h"
#include <stddef.h>
#include "app_config.h"
#include "bat.h"
#include "cap.h"
#include "chg.h"
#include "freq.h"
#include "home.h"
#include "ind.h"
#include "utility.h"

static const screen_t *const s_screens[SCR_COUNT] = {
	[SCR_HOME] = &home_screen,
	[SCR_BAT] = &bat_menu_screen,
	[SCR_BAT_SETUP] = &bat_setup_screen,
	[SCR_BAT_RUN] = &bat_run_screen,
	[SCR_CHG_SETUP] = &chg_setup_screen,
	[SCR_CHG_RUN] = &chg_run_screen,
	[SCR_CAP] = &cap_screen,
	[SCR_IND] = &ind_screen,
	[SCR_FREQ] = &freq_screen,
};

static screen_id_t s_current;
static uint32_t s_draw_tick;
static uint32_t s_blink_tick;
static bool s_blink_on;

static void draw(uint32_t now)
{
	s_draw_tick = now;
	lcd_clear();
	if (s_screens[s_current]->draw != NULL) {
		s_screens[s_current]->draw();
	}
}

void ui_init(uint32_t now)
{
	s_current = SCR_HOME;
	s_blink_tick = now;
	s_blink_on = true;
	draw(now);
}

void ui_goto(screen_id_t screen, uint32_t now)
{
	if (screen >= SCR_COUNT) {
		return;
	}
	if (s_screens[s_current]->leave != NULL) {
		s_screens[s_current]->leave(now);
	}
	s_current = screen;
	lcd_resync();
	if (s_screens[s_current]->enter != NULL) {
		s_screens[s_current]->enter(now);
	}
}

void ui_tick(uint32_t now)
{
	btn_event_t event;
	bool redraw = false;

	while (btn_poll(now, &event)) {
		if (s_screens[s_current]->event != NULL) {
			s_screens[s_current]->event(&event, now);
		}
		redraw = true;
	}

	if (s_screens[s_current]->tick != NULL) {
		s_screens[s_current]->tick(now);
	}

	if (now - s_blink_tick >= UI_BLINK_PERIOD_MS) {
		s_blink_tick = now;
		s_blink_on = !s_blink_on;
	}
	if (redraw || now - s_draw_tick >= UI_DRAW_PERIOD_MS) {
		draw(now);
	}
}

int8_t ui_direction(const btn_event_t *event)
{
	if (event->type != BTN_EVENT_PRESS && event->type != BTN_EVENT_REPEAT) {
		return 0;
	}
	if (event->button == HAL_BUTTON_PLUS) {
		return 1;
	}
	return (event->button == HAL_BUTTON_MINUS) ? -1 : 0;
}

bool ui_is_back(const btn_event_t *event)
{
	return event->button == HAL_BUTTON_BACK && event->type == BTN_EVENT_PRESS;
}

bool ui_is_page_flip(const btn_event_t *event)
{
	return event->type == BTN_EVENT_PRESS && ui_direction(event) != 0;
}

bool ui_is_ok(const btn_event_t *event)
{
	return event->button == HAL_BUTTON_OK && event->type == BTN_EVENT_SHORT;
}

uint8_t ui_cycle(uint8_t index, uint8_t count, int8_t direction)
{
	return (uint8_t)((index + count + direction) % count);
}

void ui_draw_item(const char *label, bool selected, bool editing)
{
	lcd_write_string(label);
	lcd_write_char((selected && (!editing || s_blink_on)) ? '<' : ' ');
}

void ui_write_number(uint32_t value, uint8_t int_digits, uint8_t decimals)
{
	char text[UTIL_FORMAT_SIZE];

	util_format_fixed(text, value, int_digits, decimals);
	lcd_write_string(text);
}

void ui_draw_setting(uint32_t value, uint8_t int_digits, uint8_t decimals,
		bool selected, bool editing)
{
	char text[UTIL_FORMAT_SIZE];

	util_format_fixed(text, value, int_digits, decimals);
	ui_draw_item(text, selected, editing);
}

void ui_edit_value(uint16_t *value, const btn_event_t *event, uint16_t min,
		uint16_t max)
{
	int32_t step = 1;
	int32_t result;

	if (event->held_ms >= 6000u) {
		step = 100;
	} else if (event->held_ms >= 3000u) {
		step = 10;
	}
	result = (int32_t)*value + ui_direction(event) * step;
	if (result < (int32_t)min) {
		result = min;
	} else if (result > (int32_t)max) {
		result = max;
	}
	*value = (uint16_t)result;
}

void ui_draw_rows(const char *row0, const char *row1)
{
	lcd_set_cursor(0, 0);
	lcd_write_string(row0);
	lcd_set_cursor(1, 0);
	lcd_write_string(row1);
}
