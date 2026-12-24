/*
 * chg.c - battery charging screens: setup and run
 */
#include "chg.h"
#include <stddef.h>
#include "app_config.h"
#include "bat.h"
#include "charger.h"

/* ---- setup --------------------------------------------------------------- */

enum { SET_TARGET = 0, SET_HOURS, SET_CURRENT, SET_START, SET_COUNT };

static charger_config_t s_config = {
	.target_cv = CHG_DEFAULT_TARGET_CV,
	.i_set_ma = CHG_DEFAULT_I_MA,
	.max_hours = CHG_DEFAULT_HOURS,
};
static uint8_t s_cursor;
static bool s_editing;

static void setup_enter(uint32_t now)
{
	s_editing = false;
	bat_vbat_enter(now);
}

static void edit_selected(const btn_event_t *event)
{
	switch (s_cursor) {
	case SET_TARGET:
		ui_edit_value(&s_config.target_cv, event, CHG_TARGET_MIN_CV,
				CHG_TARGET_MAX_CV);
		break;
	case SET_HOURS:
		ui_edit_value(&s_config.max_hours, event, 1, CHG_HOURS_MAX);
		break;
	case SET_CURRENT:
		ui_edit_value(&s_config.i_set_ma, event, CHG_I_MIN_MA, CHG_I_MAX_MA);
		break;
	default:
		break;
	}
}

static void setup_event(const btn_event_t *event, uint32_t now)
{
	if (event->button == HAL_BUTTON_OK && event->type == BTN_EVENT_LONG) {
		(void)charger_start(&s_config, now);
		ui_goto(SCR_CHG_RUN, now);
	} else if (ui_is_ok(event)) {
		s_editing = !s_editing && s_cursor != SET_START;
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
			s_cursor = ui_cycle(s_cursor, SET_COUNT, ui_direction(event));
		}
	}
}

/* VBAT:03.71V / CV:04.20< T:05 h */
/* I(mA): 00500< */
static void setup_draw(void)
{
	if (s_cursor == SET_START) {
		bat_draw_vbat();
		lcd_set_cursor(1, 0);
		lcd_write_string("HOLD OK TO START");
	} else if (s_cursor < SET_CURRENT) {
		bat_draw_vbat();
		lcd_set_cursor(1, 0);
		lcd_write_string("CV:");
		ui_draw_setting(s_config.target_cv, 2, 2, s_cursor == SET_TARGET,
				s_editing);
		lcd_write_string(" T:");
		ui_draw_setting(s_config.max_hours, 2, 0, s_cursor == SET_HOURS,
				s_editing);
		lcd_write_char('h');
	} else {
		lcd_write_string("I(mA): ");
		ui_draw_setting(s_config.i_set_ma, 5, 0, true, s_editing);
	}
}

const screen_t chg_setup_screen = {
	.enter = setup_enter,
	.event = setup_event,
	.tick = bat_vbat_tick,
	.draw = setup_draw,
};

/* ---- run and result ------------------------------------------------------ */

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
	charger_stop(now);
}

static void run_event(const btn_event_t *event, uint32_t now)
{
	if (ui_is_page_flip(event)) {
		s_page ^= 1u;
		s_page_tick = now;
	} else if (charger_is_active()) {
		if (ui_is_back(event)) {
			charger_stop(now); /* first BACK stops, the next one leaves */
		}
	} else if (ui_is_ok(event) || (ui_is_back(event)
			&& now - s_end_tick >= BAT_RESULT_HOLD_MS)) {
		ui_goto(SCR_CHG_SETUP, now);
	}
}

static void run_tick(uint32_t now)
{
	bool was_active = charger_is_active();

	charger_tick(now);
	if (was_active && !charger_is_active()) {
		/* Ended by itself: a BACK meant as "stop" must not lose the result. */
		s_end_tick = now;
	}
	if (now - s_page_tick >= BAT_PAGE_TOGGLE_MS) {
		s_page_tick = now;
		s_page ^= 1u;
	}
}

/* At most 8 characters: it takes the place of the target voltage. */
static const char *result_text(charger_state_t state)
{
	switch (state) {
	case CHARGER_DONE:              return "FULL";
	case CHARGER_STOPPED:           return "STOPPED";
	case CHARGER_FAULT_VOLTAGE:     return "CELL ERR";
	case CHARGER_FAULT_TEMPERATURE: return "TEMP ERR";
	case CHARGER_FAULT_TIMEOUT:     return "TIMEOUT";
	case CHARGER_FAULT_ADC:         return "ADC ERR";
	case CHARGER_FAULT_HARDWARE:    return "HW ERR";
	default:                        return NULL;
	}
}

static const char *refusal_text(charger_state_t state)
{
	switch (state) {
	case CHARGER_UNSUPPORTED:       return "NOT AVAILABLE";
	case CHARGER_REFUSED_BATTERY:   return "NO / DEAD CELL";
	case CHARGER_REFUSED_FULL:      return "ALREADY FULL";
	case CHARGER_REFUSED_CONFIG:    return "CHECK SETTINGS";
	case CHARGER_FAULT_VOLTAGE:     return "VOLTAGE TOO HIGH";
	case CHARGER_FAULT_TEMPERATURE: return "TEMP. / NO NTC";
	case CHARGER_FAULT_ADC:         return "ADC ERROR";
	default:                        return "CHARGER ERROR";
	}
}

/* I:00500mA    PRE / T: 25C */
static void draw_page1(const charger_status_t *status, const char *result)
{
	int16_t celsius = (int16_t)(status->deci_c / 10);

	if (result != NULL) {
		lcd_write_string(result);
	} else {
		lcd_write_string("I:");
		ui_write_number(status->i_ma, 5, 0);
		lcd_write_string("mA");
		lcd_set_cursor(0, 13);
		lcd_write_string(status->state == CHARGER_PRECHARGE ? "PRE"
				: status->state == CHARGER_CC ? "CC" : "CV");
	}
	lcd_set_cursor(1, 0);
	lcd_write_string("T:");
	lcd_write_char(status->deci_c < 0 ? '-' : ' ');
	ui_write_number((uint32_t)(celsius < 0 ? -celsius : celsius), 2, 0);
	lcd_write_char('C');
}

static void run_draw(void)
{
	const charger_status_t *status = charger_status();
	const char *result = result_text(status->state);

	if (!charger_is_active() && status->elapsed_ms == 0) {
		ui_draw_rows("NOT STARTED", refusal_text(status->state));
	} else if (s_page == 0) {
		bat_draw_progress(status->mah, status->elapsed_ms,
				(status->v_mv + 5u) / 10u, s_config.target_cv, result);
	} else {
		draw_page1(status, result);
	}
}

const screen_t chg_run_screen = {
	.enter = run_enter,
	.leave = run_leave,
	.event = run_event,
	.tick = run_tick,
	.draw = run_draw,
};
