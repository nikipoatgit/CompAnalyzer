/*
 * freq.c - frequency counter screen
 *
 *  Created on: Feb 9, 2026
 *      Author: nikhi
 */
#include "freq.h"
#include "freq_meter.h"
#include "utility.h"

#define SHOW_DECIMALS_BELOW_MHZ 10000000u /* millihertz, i.e. 10 kHz */

static void freq_leave(uint32_t now)
{
	(void)now;
	freq_meter_stop();
}

static void freq_event(const btn_event_t *event, uint32_t now)
{
	if (ui_is_back(event)) {
		ui_goto(SCR_HOME, now);
	}
}

static void draw_value(uint64_t millihertz)
{
	char text[UTIL_FORMAT_SIZE];

	if (millihertz < SHOW_DECIMALS_BELOW_MHZ) {
		util_format_fixed(text, (uint32_t)millihertz, 4, 3);
	} else {
		util_format_fixed(text, (uint32_t)((millihertz + 500u) / 1000u), 8, 0);
	}
	util_blank_leading_zeros(text);
	ui_draw_rows("FREQUENCY", "F: ");
	lcd_write_string(text);
	lcd_write_string(" Hz");
}

static void freq_draw(void)
{
	switch (freq_meter_state()) {
	case FREQ_METER_WAIT:
		ui_draw_rows("FREQUENCY", "MEASURING...");
		break;
	case FREQ_METER_OK:
		draw_value(freq_meter_millihertz());
		break;
	case FREQ_METER_NO_SIGNAL:
		ui_draw_rows("FREQUENCY", "NO SIGNAL");
		break;
	case FREQ_METER_UNSUPPORTED:
	default:
		ui_draw_rows("FREQUENCY", "NOT AVAILABLE");
		break;
	}
}

const screen_t freq_screen = {
	.enter = freq_meter_start,
	.leave = freq_leave,
	.event = freq_event,
	.tick = freq_meter_tick,
	.draw = freq_draw,
};
