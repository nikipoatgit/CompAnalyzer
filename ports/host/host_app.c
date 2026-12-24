/*
 * host_app.c - drive the whole application on the simulated board
 */
#include "host_app.h"

#include <string.h>
#include "app.h"
#include "app_config.h"

#define CLICK_MS (BTN_DEBOUNCE_MS * 3u)
#define SETTLE_MS (UI_DRAW_PERIOD_MS * 2u)

void host_boot(void)
{
	host_reset();
	app_init();
	host_run_ms(SETTLE_MS);
}

void host_run_step_ms(uint32_t ms, uint32_t step_ms)
{
	const uint64_t end = host_now_us() + (uint64_t)ms * 1000u;

	while (host_now_us() < end) {
		uint64_t next = host_now_us() + (uint64_t)step_ms * 1000u;

		app_tick();
		if (host_now_us() < next) {
			host_advance_us(next - host_now_us());
		}
	}
}

void host_run_ms(uint32_t ms)
{
	host_run_step_ms(ms, 1);
}

void host_hold(hal_button_t button, uint32_t ms)
{
	host_button_set(button, true);
	host_run_ms(ms);
	host_button_set(button, false);
	host_run_ms(SETTLE_MS);
}

void host_click(hal_button_t button)
{
	host_hold(button, CLICK_MS);
}

void host_long_press(hal_button_t button)
{
	host_hold(button, BTN_LONG_PRESS_MS + CLICK_MS);
}

bool host_screen_has(const char *text)
{
	return strstr(lcd_emu_row(0), text) != NULL
			|| strstr(lcd_emu_row(1), text) != NULL;
}

bool host_wait_text(const char *text, uint32_t max_ms)
{
	const uint64_t end = host_now_us() + (uint64_t)max_ms * 1000u;

	while (!host_screen_has(text)) {
		if (host_now_us() >= end) {
			return false;
		}
		host_run_ms(10);
	}
	return true;
}
