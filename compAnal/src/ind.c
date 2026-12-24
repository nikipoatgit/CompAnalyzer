/*
 * ind.c - inductance meter screen
 *
 * The unknown coil forms an LC oscillator (e.g. LM311 based) with a known
 * capacitor, and its output goes to the frequency input:
 * f = 1 / (2 pi sqrt(L C))  =>  L = 1 / ((2 pi f)^2 C)
 *
 *  Created on: Feb 9, 2026
 *      Author: nikhi
 */
#include "ind.h"
#include "app_config.h"
#include "freq_meter.h"
#include "utility.h"

#define FOUR_PI_SQUARED 39.4784176f

float ind_nanohenry(float hz, float ref_pf)
{
	/* 1e9 nH/H * 1e12 pF/F */
	return 1.0e21f / (FOUR_PI_SQUARED * hz * hz * ref_pf);
}

static void ind_leave(uint32_t now)
{
	(void)now;
	freq_meter_stop();
}

static void ind_event(const btn_event_t *event, uint32_t now)
{
	if (ui_is_back(event)) {
		ui_goto(SCR_HOME, now);
	}
}

static void draw_value(uint64_t millihertz)
{
	char text[UTIL_FORMAT_SIZE];
	float hz = (float)millihertz / 1000.0f;

	util_format_si(text, ind_nanohenry(hz, IND_REF_CAP_PF), "num ");
	ui_draw_rows("L: ", "F: ");
	lcd_set_cursor(0, 3);
	lcd_write_string(text);
	lcd_write_char('H');
	util_format_si(text, hz, " kM");
	lcd_set_cursor(1, 3);
	lcd_write_string(text);
	lcd_write_string("Hz");
}

static void ind_draw(void)
{
	freq_meter_state_t state = freq_meter_state();

	if (state == FREQ_METER_WAIT) {
		ui_draw_rows("INDUCTANCE", "MEASURING...");
	} else if (state == FREQ_METER_UNSUPPORTED) {
		ui_draw_rows("INDUCTANCE", "NOT AVAILABLE");
	} else if (state == FREQ_METER_OK
			&& freq_meter_millihertz() >= IND_MIN_HZ * 1000ull) {
		draw_value(freq_meter_millihertz());
	} else {
		ui_draw_rows("INDUCTANCE", "NO COIL");
	}
}

const screen_t ind_screen = {
	.enter = freq_meter_start,
	.leave = ind_leave,
	.event = ind_event,
	.tick = freq_meter_tick,
	.draw = ind_draw,
};
