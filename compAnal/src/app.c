/*
 * app.c - start-up and main loop of the portable application
 */
#include "app.h"
#include "app_config.h"
#include "bat.h"
#include "btn.h"
#include "hal.h"
#include "liquidcrystal_i2c.h"
#include "ui.h"

static hal_status_t s_hal_status;

static void splash(void)
{
	uint32_t start = hal_millis();

	lcd_clear();
	ui_draw_rows("  CompAnalyzer", "");
	while (hal_millis() - start < UI_SPLASH_MS) {
		hal_watchdog_kick();
		lcd_update(hal_millis());
		hal_delay_ms(1);
	}
}

void app_init(void)
{
	s_hal_status = hal_init();
	(void)lcd_init(LCD_I2C_ADDR); /* a missing display is retried later */
	splash();
	bat_init();
	btn_init();
	ui_init(hal_millis());
}

void app_tick(void)
{
	uint32_t now = hal_millis();

	hal_watchdog_kick();
	if (s_hal_status == HAL_STATUS_OK) {
		ui_tick(now);
	} else {
		/* Without working hardware no instrument may be started. */
		hal_load_emergency_off();
		lcd_clear();
		ui_draw_rows("HARDWARE ERROR", "RESTART DEVICE");
	}
	lcd_update(now);
}
