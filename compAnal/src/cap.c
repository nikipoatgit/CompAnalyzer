/*
 * cap.c - capacitance meter screen
 *
 *  Created on: Feb 9, 2026
 *      Author: nikhi
 */
#include "cap.h"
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

static void cap_draw(void)
{
	char text[UTIL_FORMAT_SIZE];

	switch (cap_meter_state()) {
	case CAP_METER_WAIT:
		ui_draw_rows("CAPACITANCE", "MEASURING...");
		break;
	case CAP_METER_OK:
		util_format_si(text, cap_meter_picofarads(), "pnum");
		ui_draw_rows("CAP     OK=ZERO", "C: ");
		lcd_write_string(text);
		lcd_write_char('F');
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
