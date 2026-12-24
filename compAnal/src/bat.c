/*
 * bat.c - battery screens: menu, voltage monitor, discharge setup and test
 *
 *  Created on: Feb 9, 2026
 *      Author: nikhi
 */
#include "bat.h"
#include "app_config.h"
#include "discharge.h"
#include "utility.h"

/* ---- shared -------------------------------------------------------------- */

static discharge_config_t s_config;
static uint16_t s_vbat_cv;
static bool s_vbat_valid;
static uint32_t s_vbat_tick;

void bat_init(void)
{
	s_config = (discharge_config_t){
		.mode = DISCHARGE_CC,
		.i_set_ma = BAT_DEFAULT_I_MA,
		.p_set_mw = BAT_DEFAULT_P_MW,
		.cutoff_cv = BAT_DEFAULT_CUTOFF_CV,
		.k = BAT_DEFAULT_K,
		.c = BAT_DEFAULT_C,
	};
}

static void vbat_enter(uint32_t now)
{
	s_vbat_tick = now;
	s_vbat_valid = discharge_read_voltage(&s_vbat_cv);
}

static void vbat_tick(uint32_t now)
{
	if (now - s_vbat_tick >= BAT_SAMPLE_PERIOD_MS) {
		vbat_enter(now);
	}
}

static void write_number(uint32_t value, uint8_t int_digits, uint8_t decimals)
{
	char text[UTIL_FORMAT_SIZE];

	util_format_fixed(text, value, int_digits, decimals);
	lcd_write_string(text);
}

static void draw_vbat(void)
{
	lcd_write_string("VBAT:");
	if (s_vbat_valid) {
		write_number(s_vbat_cv, 2, 2);
		lcd_write_char('V');
	} else {
		lcd_write_string("ERROR");
	}
}

/* ---- menu ---------------------------------------------------------------- */

enum { MENU_CHARGE = 0, MENU_DISCHARGE, MENU_COUNT };

static uint8_t s_menu_cursor;

static void menu_event(const btn_event_t *event, uint32_t now)
{
	if (ui_is_back(event)) {
		ui_goto(SCR_HOME, now);
	} else if (ui_is_ok(event)) {
		ui_goto(s_menu_cursor == MENU_CHARGE ? SCR_BAT_CHARGE : SCR_BAT_SETUP,
				now);
	} else {
		s_menu_cursor = ui_cycle(s_menu_cursor, MENU_COUNT,
				ui_direction(event));
	}
}

static void menu_draw(void)
{
	lcd_set_cursor(0, 0);
	ui_draw_item("Charging", s_menu_cursor == MENU_CHARGE, false);
	lcd_set_cursor(1, 0);
	ui_draw_item("Discharging", s_menu_cursor == MENU_DISCHARGE, false);
}

const screen_t bat_menu_screen = {
	.event = menu_event,
	.draw = menu_draw,
};

/* ---- charging: voltage monitor only -------------------------------------- */

/* The board has no charger circuit that the firmware could control, so this
 * screen never switches anything on. */
static void charge_event(const btn_event_t *event, uint32_t now)
{
	if (ui_is_back(event)) {
		ui_goto(SCR_BAT, now);
	}
}

static void charge_draw(void)
{
	ui_draw_rows("NO CHARGER HW", "");
	draw_vbat();
}

const screen_t bat_charge_screen = {
	.enter = vbat_enter,
	.event = charge_event,
	.tick = vbat_tick,
	.draw = charge_draw,
};

/* ---- discharge setup ----------------------------------------------------- */

enum {
	SET_CUTOFF = 0, SET_MODE, /* page 0 */
	SET_LEVEL, SET_K, SET_C,  /* page 1 */
	SET_COUNT
};
#define SET_FIRST_OF_PAGE_1 SET_LEVEL

static uint8_t s_set_cursor;
static bool s_editing;

static void setup_enter(uint32_t now)
{
	s_editing = false;
	vbat_enter(now);
}

/* Step grows while the button is held, to cover 5 digits in seconds. */
static uint16_t edit_step(uint32_t held_ms)
{
	if (held_ms < 3000u) {
		return 1;
	}
	return (held_ms < 6000u) ? 10 : 100;
}

/* Change *value and stop at the limits instead of wrapping around. */
static void edit_value(uint16_t *value, int8_t direction, uint16_t step,
		uint16_t min, uint16_t max)
{
	int32_t result = (int32_t)*value + (int32_t)direction * step;

	if (result < (int32_t)min) {
		result = min;
	} else if (result > (int32_t)max) {
		result = max;
	}
	*value = (uint16_t)result;
}

static void edit_selected(const btn_event_t *event)
{
	int8_t direction = ui_direction(event);
	uint16_t step = edit_step(event->held_ms);

	switch (s_set_cursor) {
	case SET_CUTOFF:
		edit_value(&s_config.cutoff_cv, direction, step, BAT_CUTOFF_MIN_CV,
				BAT_CUTOFF_MAX_CV);
		break;
	case SET_MODE:
		if (event->type == BTN_EVENT_PRESS) { /* do not flicker when held */
			s_config.mode = (s_config.mode == DISCHARGE_CC) ? DISCHARGE_CP
					: DISCHARGE_CC;
		}
		break;
	case SET_LEVEL:
		if (s_config.mode == DISCHARGE_CC) {
			edit_value(&s_config.i_set_ma, direction, step, 1, BAT_I_MAX_MA);
		} else {
			edit_value(&s_config.p_set_mw, direction, step, 1, BAT_P_MAX_MW);
		}
		break;
	case SET_K:
		edit_value(&s_config.k, direction, step, 1, 9999);
		break;
	case SET_C:
		edit_value(&s_config.c, direction, step, 0, HAL_LOAD_DUTY_MAX);
		break;
	default:
		break;
	}
}

static void setup_event(const btn_event_t *event, uint32_t now)
{
	if (event->button == HAL_BUTTON_OK && event->type == BTN_EVENT_LONG) {
		(void)discharge_start(&s_config, now);
		ui_goto(SCR_BAT_RUN, now);
	} else if (ui_is_ok(event)) {
		s_editing = !s_editing;
	} else if (ui_is_back(event)) {
		if (s_editing) {
			s_editing = false;
		} else {
			ui_goto(SCR_BAT, now);
		}
	} else if (ui_direction(event) != 0) {
		if (s_editing) {
			edit_selected(event);
		} else {
			s_set_cursor = ui_cycle(s_set_cursor, SET_COUNT,
					ui_direction(event));
		}
	}
}

static void draw_setting(uint8_t item, uint32_t value, uint8_t int_digits,
		uint8_t decimals)
{
	char text[UTIL_FORMAT_SIZE];

	util_format_fixed(text, value, int_digits, decimals);
	ui_draw_item(text, s_set_cursor == item, s_editing);
}

static void setup_draw(void)
{
	if (s_set_cursor < SET_FIRST_OF_PAGE_1) {
		draw_vbat();
		lcd_set_cursor(1, 0);
		lcd_write_string("CV:");
		draw_setting(SET_CUTOFF, s_config.cutoff_cv, 2, 2);
		lcd_set_cursor(1, 11);
		lcd_write_string("M:");
		ui_draw_item(s_config.mode == DISCHARGE_CC ? "CC" : "CP",
				s_set_cursor == SET_MODE, s_editing);
	} else {
		if (s_config.mode == DISCHARGE_CC) {
			lcd_write_string("I(mA): ");
			draw_setting(SET_LEVEL, s_config.i_set_ma, 5, 0);
		} else {
			lcd_write_string("P(mW): ");
			draw_setting(SET_LEVEL, s_config.p_set_mw, 5, 0);
		}
		lcd_set_cursor(1, 0);
		lcd_write_string("K:");
		draw_setting(SET_K, s_config.k, 1, 3);
		lcd_write_string("C:");
		draw_setting(SET_C, s_config.c, 5, 0);
	}
}

const screen_t bat_setup_screen = {
	.enter = setup_enter,
	.event = setup_event,
	.tick = vbat_tick,
	.draw = setup_draw,
};

/* ---- discharge test and its result --------------------------------------- */

static uint8_t s_page;
static uint32_t s_page_tick;

static void run_enter(uint32_t now)
{
	s_page = 0;
	s_page_tick = now;
}

static void run_leave(uint32_t now)
{
	discharge_stop(now);
}

static bool run_has_result(void)
{
	discharge_state_t state = discharge_status()->state;

	return state == DISCHARGE_DONE || state == DISCHARGE_STOPPED;
}

static void run_event(const btn_event_t *event, uint32_t now)
{
	if (ui_direction(event) != 0) {
		s_page ^= 1u;
		s_page_tick = now;
	} else if (discharge_status()->state == DISCHARGE_RUNNING) {
		if (ui_is_back(event)) {
			discharge_stop(now); /* first BACK stops, the next one leaves */
		}
	} else if (ui_is_back(event) || ui_is_ok(event)) {
		ui_goto(SCR_BAT_SETUP, now);
	}
}

static void run_tick(uint32_t now)
{
	discharge_tick(now);
	if (now - s_page_tick >= BAT_PAGE_TOGGLE_MS) {
		s_page_tick = now;
		s_page ^= 1u;
		lcd_resync(); /* a test lasts hours next to a switching load */
	}
}

static const char *state_text(discharge_state_t state)
{
	switch (state) {
	case DISCHARGE_RUNNING:        return "RUN";
	case DISCHARGE_DONE:           return "END";
	case DISCHARGE_STOPPED:        return "OFF";
	case DISCHARGE_REFUSED_LOW:    return "BATTERY LOW";
	case DISCHARGE_REFUSED_CONFIG: return "CHECK I, K, C";
	case DISCHARGE_FAULT_ADC:      return "ADC ERROR";
	case DISCHARGE_FAULT_LOAD:     return "LOAD ERROR";
	case DISCHARGE_IDLE:
	default:                       return "IDLE";
	}
}

/* mAh:01234  12:34 / V:03.71 CV:03.00 */
static void run_draw_page0(const discharge_status_t *status)
{
	uint32_t minutes = status->elapsed_ms / 60000u;

	lcd_write_string("mAh:");
	write_number(status->mah, 5, 0);
	lcd_set_cursor(0, 11);
	write_number(minutes / 60u, 2, 0);
	lcd_write_char(':');
	write_number(minutes % 60u, 2, 0);
	lcd_set_cursor(1, 0);
	lcd_write_string("V:");
	write_number(status->v_cv, 2, 2);
	lcd_set_cursor(1, 8);
	lcd_write_string("CV:");
	write_number(s_config.cutoff_cv, 2, 2);
}

/* I:00500mA    RUN / mWh:000123 */
static void run_draw_page1(const discharge_status_t *status)
{
	lcd_write_string("I:");
	write_number(status->i_ma, 5, 0);
	lcd_write_string("mA");
	lcd_set_cursor(0, 13);
	lcd_write_string(state_text(status->state));
	lcd_set_cursor(1, 0);
	lcd_write_string("mWh:");
	write_number(status->mwh, 6, 0);
}

static void run_draw(void)
{
	const discharge_status_t *status = discharge_status();

	if (status->state != DISCHARGE_RUNNING && !run_has_result()) {
		ui_draw_rows("TEST STOPPED", state_text(status->state));
	} else if (s_page == 0) {
		run_draw_page0(status);
	} else {
		run_draw_page1(status);
	}
}

const screen_t bat_run_screen = {
	.enter = run_enter,
	.leave = run_leave,
	.event = run_event,
	.tick = run_tick,
	.draw = run_draw,
};
