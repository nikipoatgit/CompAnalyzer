/*
 * bat.c - battery screens: menu, discharge setup and test
 *
 *  Created on: Feb 9, 2026
 *      Author: nikhi
 */
#include "bat.h"
#include <stddef.h>
#include "app_config.h"
#include "battery.h"
#include "discharge.h"

/* ---- shared -------------------------------------------------------------- */

static discharge_config_t s_config;
static uint32_t s_vbat_mv;
static battery_read_t s_vbat_read;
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

void bat_vbat_enter(uint32_t now)
{
	s_vbat_tick = now;
	s_vbat_read = battery_read_mv(&s_vbat_mv);
}

void bat_vbat_tick(uint32_t now)
{
	if (now - s_vbat_tick >= BAT_SAMPLE_PERIOD_MS) {
		bat_vbat_enter(now);
	}
}

void bat_draw_vbat(void)
{
	lcd_write_string("VBAT:");
	if (s_vbat_read == BATTERY_READ_TOO_HIGH) {
		lcd_write_string("TOO HIGH");
	} else if (s_vbat_read == BATTERY_READ_OK) {
		ui_write_number((s_vbat_mv + 5u) / 10u, 2, 2);
		lcd_write_char('V');
	} else if (s_vbat_read == BATTERY_READ_UNSUPPORTED) {
		lcd_write_string("NONE");
	} else {
		lcd_write_string("ERROR");
	}
}

/* mAh:01234  12:34 / V:03.71 CV:03.00, or the result instead of CV */
void bat_draw_progress(uint32_t mah, uint32_t elapsed_ms, uint32_t v_cv,
		uint32_t limit_cv, const char *result)
{
	uint32_t minutes = elapsed_ms / 60000u;

	lcd_write_string("mAh:");
	ui_write_number(mah, 5, 0);
	lcd_set_cursor(0, 11);
	ui_write_number(minutes / 60u, 2, 0);
	lcd_write_char(':');
	ui_write_number(minutes % 60u, 2, 0);
	lcd_set_cursor(1, 0);
	lcd_write_string("V:");
	ui_write_number(v_cv, 2, 2);
	lcd_set_cursor(1, 8);
	if (result != NULL) {
		lcd_write_string(result);
	} else {
		lcd_write_string("CV:");
		ui_write_number(limit_cv, 2, 2);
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
		ui_goto(s_menu_cursor == MENU_CHARGE ? SCR_CHG_SETUP : SCR_BAT_SETUP,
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

/* ---- discharge setup ----------------------------------------------------- */

enum {
	SET_CUTOFF = 0, SET_MODE, /* page 0 */
	SET_LEVEL, SET_K, SET_C,  /* page 1 */
	SET_START,                /* page 2 */
	SET_COUNT
};
#define SET_FIRST_OF_PAGE_1 SET_LEVEL

static uint8_t s_set_cursor;
static bool s_editing;

static void setup_enter(uint32_t now)
{
	s_editing = false;
	bat_vbat_enter(now);
}

static void edit_selected(const btn_event_t *event)
{
	switch (s_set_cursor) {
	case SET_CUTOFF:
		ui_edit_value(&s_config.cutoff_cv, event, BAT_CUTOFF_MIN_CV,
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
			ui_edit_value(&s_config.i_set_ma, event, 1, BAT_I_MAX_MA);
		} else {
			ui_edit_value(&s_config.p_set_mw, event, 1, BAT_P_MAX_MW);
		}
		break;
	case SET_K:
		ui_edit_value(&s_config.k, event, 1, 9999);
		break;
	case SET_C:
		ui_edit_value(&s_config.c, event, 0, HAL_LOAD_DUTY_MAX);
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
		s_editing = !s_editing && s_set_cursor != SET_START;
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

static void setup_draw(void)
{
	if (s_set_cursor == SET_START) {
		bat_draw_vbat();
		lcd_set_cursor(1, 0);
		lcd_write_string("HOLD OK TO START");
	} else if (s_set_cursor < SET_FIRST_OF_PAGE_1) {
		bat_draw_vbat();
		lcd_set_cursor(1, 0);
		lcd_write_string("CV:");
		ui_draw_setting(s_config.cutoff_cv, 2, 2,
				s_set_cursor == SET_CUTOFF, s_editing);
		lcd_set_cursor(1, 11);
		lcd_write_string("M:");
		ui_draw_item(s_config.mode == DISCHARGE_CC ? "CC" : "CP",
				s_set_cursor == SET_MODE, s_editing);
	} else {
		if (s_config.mode == DISCHARGE_CC) {
			lcd_write_string("I(mA): ");
			ui_draw_setting(s_config.i_set_ma, 5, 0,
				s_set_cursor == SET_LEVEL, s_editing);
		} else {
			lcd_write_string("P(mW): ");
			ui_draw_setting(s_config.p_set_mw, 5, 0,
				s_set_cursor == SET_LEVEL, s_editing);
		}
		lcd_set_cursor(1, 0);
		lcd_write_string("K:");
		ui_draw_setting(s_config.k, 1, 3,
				s_set_cursor == SET_K, s_editing);
		lcd_write_string("C:");
		ui_draw_setting(s_config.c, 5, 0,
				s_set_cursor == SET_C, s_editing);
	}
}

const screen_t bat_setup_screen = {
	.enter = setup_enter,
	.event = setup_event,
	.tick = bat_vbat_tick,
	.draw = setup_draw,
};

/* ---- discharge test and its result --------------------------------------- */

static uint8_t s_page;
static uint32_t s_page_tick;
static uint32_t s_end_tick;

static void run_enter(uint32_t now)
{
	s_page = 0;
	s_page_tick = now;
	s_end_tick = now - BAT_RESULT_HOLD_MS;
}

static void run_leave(uint32_t now)
{
	discharge_stop(now);
}

static void run_event(const btn_event_t *event, uint32_t now)
{
	if (ui_is_page_flip(event)) {
		s_page ^= 1u;
		s_page_tick = now;
	} else if (discharge_status()->state == DISCHARGE_RUNNING) {
		if (ui_is_back(event)) {
			discharge_stop(now); /* first BACK stops, the next one leaves */
		}
	} else if (ui_is_ok(event) || (ui_is_back(event)
			&& now - s_end_tick >= BAT_RESULT_HOLD_MS)) {
		ui_goto(SCR_BAT_SETUP, now);
	}
}

static void run_tick(uint32_t now)
{
	bool was_active = discharge_status()->state == DISCHARGE_RUNNING;

	discharge_tick(now);
	if (was_active && !(discharge_status()->state == DISCHARGE_RUNNING)) {
		/* Ended by itself: a BACK meant as "stop" must not lose the result. */
		s_end_tick = now;
	}
	if (now - s_page_tick >= BAT_PAGE_TOGGLE_MS) {
		s_page_tick = now;
		s_page ^= 1u;
	}
}

/* At most 8 characters: it takes the place of the cutoff voltage. */
static const char *result_text(discharge_state_t state)
{
	switch (state) {
	case DISCHARGE_DONE:       return "END";
	case DISCHARGE_STOPPED:    return "STOPPED";
	case DISCHARGE_FAULT_ADC:  return "ADC ERR";
	case DISCHARGE_FAULT_LOAD: return "LOAD ERR";
	case DISCHARGE_FAULT_HOT:  return "TOO HOT";
	case DISCHARGE_FAULT_HIGH: return "V HIGH";
	case DISCHARGE_IDLE:
	case DISCHARGE_RUNNING:
	case DISCHARGE_UNSUPPORTED:
	case DISCHARGE_REFUSED_LOW:
	case DISCHARGE_REFUSED_HIGH:
	case DISCHARGE_REFUSED_CONFIG:
	default:                   return NULL;
	}
}

static const char *refusal_text(discharge_state_t state)
{
	switch (state) {
	case DISCHARGE_UNSUPPORTED:    return "NOT AVAILABLE";
	case DISCHARGE_REFUSED_LOW:    return "BATTERY LOW";
	case DISCHARGE_REFUSED_HIGH:   return "VOLTAGE TOO HIGH";
	case DISCHARGE_REFUSED_CONFIG: return "CHECK I, K, C";
	case DISCHARGE_FAULT_ADC:      return "ADC ERROR";
	default:                       return "LOAD ERROR";
	}
}

static void run_draw(void)
{
	const discharge_status_t *status = discharge_status();
	const char *result = result_text(status->state);

	if (status->state != DISCHARGE_RUNNING && status->elapsed_ms == 0) {
		ui_draw_rows("NOT STARTED", refusal_text(status->state));
	} else if (s_page == 0) {
		bat_draw_progress(status->mah, status->elapsed_ms, status->v_cv,
				s_config.cutoff_cv, result);
	} else {
		/* I:00500mA    RUN / mWh:000123 */
		if (result != NULL) {
			lcd_write_string(result);
		} else {
			lcd_write_string("I:");
			ui_write_number(status->i_ma, 5, 0);
			lcd_write_string("mA    RUN");
		}
		lcd_set_cursor(1, 0);
		lcd_write_string("mWh:");
		ui_write_number(status->mwh, 6, 0);
	}
}

const screen_t bat_run_screen = {
	.enter = run_enter,
	.leave = run_leave,
	.event = run_event,
	.tick = run_tick,
	.draw = run_draw,
};
