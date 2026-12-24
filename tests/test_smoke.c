/*
 * test_smoke.c - the firmware boots to the home menu
 */
#include "app.h"
#include "host_app.h"
#include "test.h"

TEST(boots_to_the_home_menu)
{
	host_boot();
	CHECK_STR(lcd_emu_row(0), "BAT<       CAP  ");
	CHECK_STR(lcd_emu_row(1), "IND        FREQ ");
	CHECK(lcd_emu_backlight());
	CHECK_EQ(host_load_max_duty(), 0);
	CHECK_STR(lcd_emu_first_violation(), "");
	CHECK(host_watchdog_started());
	CHECK(host_watchdog_longest_us() < HAL_WATCHDOG_MIN_MS * 1000u);
}

TEST(shows_the_splash_screen_first)
{
	host_reset();
	app_init();
	CHECK(host_screen_has("CompAnalyzer"));
}
