/*
 * cap.c - capacitance meter screen
 *
 *  Created on: Feb 9, 2026
 *      Author: nikhi
 */
#include "cap.h"
#include "app_config.h"
#include "cap_meter.h"
#include "utility.h"

static void cap_leave(uint32_t now)
{
	(void)now;
	cap_meter_stop();
}

static void cap_event(const btn_event_t *event, uint32_t now)
{
	if (ui_is_back(event)) {
		ui_goto(SCR_HOME, now);
	} else if (ui_is_ok(event)) {
		cap_meter_zero();
	}
}

/* C: 123.45uF / ESR:00.12 D:0.05 */
static void draw_value(void)
{
	char text[UTIL_FORMAT_SIZE];
	float picofarads = cap_meter_picofarads();
	float esr;

	util_format_si(text, picofarads, "pnum");
	ui_draw_rows("C: ", "");
	lcd_set_cursor(0, 3);
	lcd_write_string(text);
	lcd_write_char('F');
	lcd_set_cursor(1, 0);
	if (cap_meter_esr(&esr)) {
		/* D = tan(delta) = 2 pi f C ESR */
		float dissipation = 6.2831853f * CAP_DISSIPATION_HZ * picofarads
				* 1.0e-12f * esr;

		if (dissipation > 9.99f) {
			dissipation = 9.99f;
		}
		lcd_write_string("ESR:");
		ui_write_number((uint32_t)(esr * 100.0f + 0.5f), 2, 2);
		lcd_write_string(" D:");
		ui_write_number((uint32_t)(dissipation * 100.0f + 0.5f), 1, 2);
	} else if (cap_meter_can_zero()) {
		lcd_write_string("OK=ZERO");
	}
}

static void cap_draw(void)
{
	switch (cap_meter_state()) {
	case CAP_METER_WAIT:
		ui_draw_rows("CAPACITANCE", "MEASURING...");
		break;
	case CAP_METER_OK:
		draw_value();
		break;
	case CAP_METER_OVER_RANGE:
		ui_draw_rows("CAPACITANCE", "OVER RANGE");
		break;
	case CAP_METER_NOT_EMPTY:
		ui_draw_rows("CAP IS CHARGED", "DISCHARGE FIRST");
		break;
	case CAP_METER_ADC_ERROR:
		ui_draw_rows("CAPACITANCE", "ADC ERROR");
		break;
	case CAP_METER_UNSUPPORTED:
	default:
		ui_draw_rows("CAPACITANCE", "NOT AVAILABLE");
		break;
	}
}

const screen_t cap_screen = {
	.enter = cap_meter_start,
	.leave = cap_leave,
	.event = cap_event,
	.tick = cap_meter_tick,
	.draw = cap_draw,
};
