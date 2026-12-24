/*
 * test_app.c - whole-device scenarios: discharge tests, failures, a display
 * that comes and goes, and long random operation. Operated only through the
 * buttons, judged by the display and by what the electronic load does.
 */
#include <math.h>
#include "app.h"
#include "app_config.h"
#include "host_app.h"
#include "liquidcrystal_i2c.h"
#include "test.h"

#define PLUS HAL_BUTTON_PLUS
#define MINUS HAL_BUTTON_MINUS
#define OK HAL_BUTTON_OK
#define BACK HAL_BUTTON_BACK

/* ---- helpers ------------------------------------------------------------- */

static bool load_is_off(void)
{
	return host_load_duty() == 0 || host_load_emergency();
}

static void check_health(void)
{
	CHECK(host_watchdog_started());
	CHECK(host_watchdog_longest_us() < HAL_WATCHDOG_MIN_MS * 1000u);
	CHECK_STR(lcd_emu_first_violation(), "");
}

/*
 * Every picture the device may show. Any cut-off, stale, shifted or misplaced
 * text fails to match. '#' digit, '?' cursor or blank, '!' sign, '~' part of a number
 * with blanked leading zeros, '%' SI prefix or blank.
 */
typedef enum { ANY, HOME, SETUP, RUN_P0, RUN_ON, RUN_OVER } kind_t;

static const struct {
	kind_t kind;
	const char *row[2];
} s_pictures[] = {
	{ HOME, { "BAT?       CAP? ", "IND?       FREQ?" } },
	{ ANY, { "Charging?       ", "Discharging?    " } },
	{ ANY, { "VBAT:##.##V     ", "CV:##.##? T:##?h" } },
	{ ANY, { "I(mA): #####?   ", "                " } },
	{ ANY, { "VBAT:##.##V     ", "HOLD OK TO START" } },
	{ ANY, { "VBAT:TOO HIGH   ", "HOLD OK TO START" } },
	{ ANY, { "I:#####mA    PRE", "T:!##C          " } },
	{ ANY, { "I:#####mA    CC ", "T:!##C          " } },
	{ ANY, { "I:#####mA    CV ", "T:!##C          " } },
	{ RUN_OVER, { "STOPPED         ", "T:!##C          " } },
	{ RUN_OVER, { "FULL            ", "T:!##C          " } },
	{ RUN_OVER, { "TIMEOUT         ", "T:!##C          " } },
	{ RUN_OVER, { "CELL ERR        ", "T:!##C          " } },
	{ RUN_OVER, { "NOT STARTED     ", "NO / DEAD CELL  " } },
	{ RUN_OVER, { "NOT STARTED     ", "ALREADY FULL    " } },
	{ RUN_OVER, { "NOT STARTED     ", "CHECK SETTINGS  " } },
	{ RUN_OVER, { "mAh:#####  ##:##", "V:##.## FULL    " } },
	{ RUN_OVER, { "mAh:#####  ##:##", "V:##.## CELL ERR" } },
	{ RUN_OVER, { "mAh:#####  ##:##", "V:##.## TIMEOUT " } },
	{ RUN_OVER, { "mAh:#####  ##:##", "V:##.## END     " } },
	{ RUN_OVER, { "mAh:#####  ##:##", "V:##.## STOPPED " } },
	{ SETUP, { "VBAT:##.##V     ", "CV:##.##?  M:CC?" } },
	{ SETUP, { "VBAT:##.##V     ", "CV:##.##?  M:CP?" } },
	{ SETUP, { "I(mA): #####?   ", "K:#.###?C:#####?" } },
	{ SETUP, { "P(mW): #####?   ", "K:#.###?C:#####?" } },
	{ RUN_P0, { "mAh:#####  ##:##", "V:##.## CV:##.##" } },
	{ RUN_ON, { "I:#####mA    RUN", "mWh:######      " } },
	{ RUN_OVER, { "END             ", "mWh:######      " } },
	{ RUN_OVER, { "STOPPED         ", "mWh:######      " } },
	{ RUN_OVER, { "NOT STARTED     ", "BATTERY LOW     " } },
	{ RUN_OVER, { "NOT STARTED     ", "CHECK I, K, C   " } },
	{ ANY, { "CAPACITANCE     ", "MEASURING...    " } },
	{ ANY, { "CAPACITANCE     ", "OVER RANGE      " } },
	{ ANY, { "CAP IS CHARGED  ", "DISCHARGE FIRST " } },
	{ ANY, { "C: ~~~~~#%F     ", "OK=ZERO         " } },
	{ ANY, { "C: ~~~~~#%F     ", "                " } },
	{ ANY, { "C: ~~~~~#%F     ", "ESR:##.## D:#.##" } },
	{ ANY, { "INDUCTANCE      ", "MEASURING...    " } },
	{ ANY, { "INDUCTANCE      ", "NO COIL         " } },
	{ ANY, { "L: ~~~~~#%H     ", "F: ~~~~~#%Hz    " } },
	{ ANY, { "FREQUENCY       ", "MEASURING...    " } },
	{ ANY, { "FREQUENCY       ", "NO SIGNAL       " } },
	{ ANY, { "FREQUENCY       ", "F: ~~~~~~~# Hz  " } },
};

static bool row_matches(const char *text, const char *pattern)
{
	for (; *pattern != '\0'; text++, pattern++) {
		const char *allowed;

		switch (*pattern) {
		case '#': allowed = "0123456789"; break;
		case '!': allowed = " -"; break;
		case '?': allowed = " <"; break;
		case '~': allowed = " .0123456789"; break;
		case '%': allowed = " pnumkM"; break;
		default:
			if (*text != *pattern) {
				return false;
			}
			continue;
		}
		if (*text == '\0' || strchr(allowed, *text) == NULL) {
			return false;
		}
	}
	return *text == '\0';
}

/* Index in s_pictures of what is on the display, -1 if nothing fits. */
static int picture(void)
{
	for (size_t i = 0; i < sizeof s_pictures / sizeof s_pictures[0]; i++) {
		if (row_matches(lcd_emu_row(0), s_pictures[i].row[0])
				&& row_matches(lcd_emu_row(1), s_pictures[i].row[1])) {
			return (int)i;
		}
	}
	return -1;
}

static kind_t kind(void)
{
	int i = picture();

	return (i < 0) ? ANY : s_pictures[i].kind;
}

/* A changed picture needs a few passes to reach the display. */
static bool picture_is_good(void)
{
	for (int i = 0; i < 100; i++) {
		if (picture() >= 0) {
			return true;
		}
		host_run_ms(1);
	}
	TEST_FAIL("unknown picture \"%s\" / \"%s\"", lcd_emu_row(0),
			lcd_emu_row(1));
	return false;
}

static void open_setup(void)
{
	CHECK_EQ(kind(), HOME);
	host_click(OK);
	host_click(PLUS);
	host_click(OK);
	CHECK_EQ(kind(), SETUP);
}

static void click_times(hal_button_t button, int count)
{
	while (count-- > 0) {
		host_click(button);
	}
}

static void choose_constant_power(void)
{
	host_click(PLUS);
	host_click(OK);
	host_click(PLUS);
	host_click(OK);
	CHECK(host_screen_has("M:CP"));
}

/* Current and energy page, whichever page is showing. */
static void show_current_page(void)
{
	if (host_screen_has("mAh:")) {
		host_click(PLUS);
	}
	CHECK(host_screen_has("mWh:"));
}

static void show_capacity_page(void)
{
	if (!host_screen_has("mAh:")) {
		host_click(PLUS);
	}
	CHECK(host_screen_has("mAh:"));
}

static long digits_at(int row, int col)
{
	return strtol(lcd_emu_row(row) + col, NULL, 10);
}

/* ---- discharge tests ----------------------------------------------------- */

TEST(constant_current_test_until_cutoff)
{
	host_battery_t battery = host_battery_default();
	double energy_mwh = 0.0;
	double hours;
	uint64_t start_us;
	uint32_t passes = 0;
	long mah, minutes;

	host_boot();
	host_battery_set_model(&battery);
	open_setup();
	CHECK_EQ(host_load_max_duty(), 0);
	host_long_press(OK);
	start_us = host_now_us();
	CHECK(fabs(host_load_current_ma() - BAT_DEFAULT_I_MA) < 1.0);

	while (!load_is_off() && passes++ < 200000) {
		double mwh = host_battery_mv() * host_load_current_ma() / 1000.0;
		uint64_t before = host_now_us();

		CHECK(fabs(host_load_current_ma() - BAT_DEFAULT_I_MA) < 1.0);
		host_run_step_ms(100, 10);
		energy_mwh += mwh * (double)(host_now_us() - before) / 3.6e9;
	}
	hours = (double)(host_now_us() - start_us) / 3.6e9;

	/* Ended at the cutoff voltage, measured under load. */
	CHECK(load_is_off());
	CHECK(fabs(host_battery_mv() - BAT_DEFAULT_I_MA * 0.05 - 3000.0) < 10.0);

	host_run_ms(300);
	show_current_page();
	CHECK(host_screen_has("END"));
	CHECK(fabs((double)digits_at(1, 4) - energy_mwh) < energy_mwh * 0.01);
	show_capacity_page();
	mah = digits_at(0, 4);
	minutes = digits_at(0, 11) * 60 + digits_at(0, 14);
	CHECK(fabs((double)mah - host_battery_drawn_mah()) < 2.0);
	CHECK(fabs((double)minutes - hours * 60.0) <= 1.0);

	/* The result stays until it is dismissed, and nothing restarts. */
	host_run_step_ms(600000, 10);
	show_capacity_page();
	CHECK_EQ(digits_at(0, 4), mah);
	CHECK(load_is_off());
	host_click(BACK);
	CHECK_EQ(kind(), SETUP);
	click_times(BACK, 2);
	CHECK_EQ(kind(), HOME);
	CHECK(load_is_off());
	check_health();
}

TEST(constant_power_test_until_cutoff)
{
	host_battery_t battery = host_battery_default();
	uint32_t passes = 0;

	host_boot();
	battery.capacity_mah = 400;
	host_battery_set_model(&battery);
	open_setup();
	choose_constant_power();
	host_long_press(OK);
	CHECK(!load_is_off());
	while (!load_is_off() && passes++ < 200000) {
		double mw = host_battery_mv() * host_load_current_ma() / 1000.0;

		/* One PWM step is 9 mA, about 3 % here. */
		CHECK(mw > BAT_DEFAULT_P_MW * 0.95 && mw < BAT_DEFAULT_P_MW * 1.05);
		host_run_step_ms(200, 10);
	}
	host_run_ms(300);
	show_current_page();
	CHECK(host_screen_has("END"));
	show_capacity_page();
	CHECK(fabs((double)digits_at(0, 4) - host_battery_drawn_mah())
			< host_battery_drawn_mah() * 0.03);
	check_health();
}

/* discharge.h: i_ma is the "current being drawn now". The battery model has
 * exactly the default calibration, so there is no excuse for a difference. */
TEST(the_shown_current_is_the_drawn_current)
{
	static const int below_default[] = { 0, 4, 495 }; /* 500, 496, 5 mA */
	host_battery_t battery = host_battery_default();

	host_boot();
	host_battery_set_model(&battery);
	open_setup();
	click_times(PLUS, 2);
	for (int i = 0; i < 3; i++) {
		host_click(OK);
		click_times(MINUS, below_default[i] - (i > 0 ? below_default[i - 1]
				: 0));
		host_click(OK);
		CHECK_EQ(digits_at(0, 7), 500 - below_default[i]);
		host_long_press(OK);
		if (!host_screen_has("NOT STARTED")) { /* refusing is honest too */
			show_current_page();
			if (fabs((double)digits_at(0, 2) - host_load_current_ma())
					> 1.0) {
				TEST_FAIL("shows %ld mA, draws %.1f mA", digits_at(0, 2),
						host_load_current_ma());
			}
			host_click(BACK);
		}
		host_click(BACK);
		CHECK_EQ(kind(), SETUP);
	}
	check_health();
}

TEST(back_stops_a_test_and_the_next_back_leaves_it)
{
	host_boot();
	open_setup();
	host_long_press(OK);
	CHECK(!load_is_off());
	host_run_ms(3000);

	host_button_set(BACK, true);
	host_run_ms(50); /* the load must not wait for the release */
	CHECK(load_is_off());
	host_button_set(BACK, false);
	host_run_ms(300);
	show_current_page();
	CHECK(host_screen_has("STOPPED"));

	host_click(BACK);
	CHECK_EQ(kind(), SETUP);
	click_times(BACK, 2);
	CHECK_EQ(kind(), HOME);
	CHECK(load_is_off());
	check_health();
}

TEST(only_back_ends_a_running_test)
{
	host_boot();
	open_setup();
	host_long_press(OK);
	for (int i = 0; i < 10; i++) {
		host_click(OK);
		CHECK(!load_is_off());
		host_long_press(OK);
		CHECK(!load_is_off());
		host_click(i % 2 == 0 ? PLUS : MINUS);
		CHECK(!load_is_off());
	}
	host_click(BACK);
	CHECK(load_is_off());
	check_health();
}

TEST(a_second_test_starts_from_zero)
{
	host_boot();
	open_setup();
	host_long_press(OK);
	host_run_step_ms(600000, 10); /* 10 min at 500 mA = 83 mAh */
	host_click(BACK);
	show_capacity_page();
	CHECK(labs(digits_at(0, 4) - 83) <= 1);
	CHECK_EQ(digits_at(0, 14), 10);
	host_click(OK);
	CHECK_EQ(kind(), SETUP);
	host_long_press(OK);
	CHECK(!load_is_off());
	show_capacity_page();
	CHECK_EQ(digits_at(0, 4), 0);
	CHECK_EQ(digits_at(0, 14), 0);
	click_times(BACK, 2);
	CHECK(load_is_off());
	check_health();
}

TEST(the_result_pages_alternate_and_follow_the_buttons)
{
	int changes = 0;
	kind_t last;

	host_boot();
	open_setup();
	host_long_press(OK);
	last = kind();
	CHECK(last == RUN_P0);
	for (int i = 0; i < 6000; i++) { /* one minute */
		kind_t next;

		host_run_ms(10);
		next = kind();
		if (next != ANY && next != last) {
			last = next;
			changes++;
		}
	}
	CHECK(labs(changes - (long)(60000u / BAT_PAGE_TOGGLE_MS)) <= 1);

	for (int i = 0; i < 6; i++) {
		last = kind();
		host_click(i % 2 == 0 ? PLUS : MINUS);
		CHECK(kind() != last);
	}
	/* A page chosen by hand stays for the full time. */
	last = kind();
	host_run_ms(BAT_PAGE_TOGGLE_MS - 1000u);
	CHECK(kind() == last);
	host_run_ms(1500);
	CHECK(kind() != last);
	host_click(BACK);
	check_health();
}

TEST(a_test_is_refused_below_the_cutoff)
{
	host_boot();
	host_battery_set_mv(2900);
	open_setup();
	host_long_press(OK);
	CHECK_STR(lcd_emu_row(0), "NOT STARTED     ");
	CHECK_STR(lcd_emu_row(1), "BATTERY LOW     ");
	CHECK_EQ(host_load_max_duty(), 0);
	host_click(BACK);
	CHECK_EQ(kind(), SETUP);
	check_health();
}

TEST(a_test_is_refused_with_an_impossible_calibration)
{
	host_boot();
	open_setup();
	click_times(MINUS, 2); /* wraps around to START, then C */
	host_click(OK);
	host_hold(PLUS, 20000);
	CHECK(host_screen_has("C:04095"));
	host_long_press(OK);
	CHECK_STR(lcd_emu_row(1), "CHECK I, K, C   ");
	CHECK_EQ(host_load_max_duty(), 0);
	host_click(OK);
	CHECK_EQ(kind(), SETUP);
	check_health();
}

TEST(a_test_runs_across_the_wrap_of_the_millisecond_counter)
{
	/* One minute before 2^32 ms. */
	host_reset_at(((1ull << 32) - 60000u) * 1000u);
	app_init();
	host_run_ms(300);
	open_setup();
	host_long_press(OK);
	host_run_step_ms(600000, 10);
	CHECK((host_now_us() / 1000u) >> 32 == 1);
	CHECK(!load_is_off());
	host_click(BACK);
	CHECK(load_is_off());
	show_capacity_page();
	CHECK(labs(digits_at(0, 4) - 83) <= 1);
	check_health();
}

/* ---- failures ------------------------------------------------------------ */

TEST(a_dead_adc_ends_the_test)
{
	host_boot();
	open_setup();
	host_long_press(OK);
	host_adc_fail(HAL_ADC_BATTERY, HAL_STATUS_TIMEOUT, HOST_FOREVER);
	host_run_ms(1000);
	CHECK(load_is_off());
	CHECK(host_screen_has("ADC ERR"));
	host_run_ms(BAT_RESULT_HOLD_MS);
	click_times(BACK, 3);
	CHECK_EQ(kind(), HOME);
	check_health();
}

TEST(a_single_adc_error_does_not_end_the_test)
{
	host_boot();
	open_setup();
	host_long_press(OK);
	for (int i = 0; i < 20; i++) {
		host_adc_fail(HAL_ADC_BATTERY, HAL_STATUS_ERROR, 1);
		host_run_ms(500);
		CHECK(!load_is_off());
	}
	host_click(BACK);
	CHECK(load_is_off());
	check_health();
}

TEST(a_load_that_does_not_switch_off_is_forced_off)
{
	host_boot();
	open_setup();
	host_long_press(OK);
	host_load_fail(HOST_FOREVER);
	host_click(BACK);
	CHECK(host_load_emergency());
	CHECK(host_screen_has("LOAD ERR"));
	click_times(BACK, 3);
	CHECK_EQ(kind(), HOME);
	check_health();
}

/* The forced-off pin only comes back with a reset, so a new test cannot run. */
TEST(no_test_seems_to_run_after_a_forced_off)
{
	host_battery_t battery = host_battery_default();

	host_boot();
	host_battery_set_model(&battery);
	open_setup();
	host_long_press(OK);
	host_load_fail(1);
	host_click(BACK);
	CHECK(host_load_emergency());
	host_click(BACK);
	CHECK_EQ(kind(), SETUP);
	host_long_press(OK);
	CHECK(host_load_current_ma() == 0.0);
	CHECK(host_screen_has("NOT STARTED"));
	check_health();
}

TEST(a_failed_start_up_locks_the_device)
{
	host_reset();
	host_init_fail(HAL_STATUS_ERROR);
	app_init();
	host_run_ms(300);
	for (int i = 0; i < 12; i++) {
		CHECK_STR(lcd_emu_row(0), "HARDWARE ERROR  ");
		CHECK_STR(lcd_emu_row(1), "RESTART DEVICE  ");
		CHECK(host_load_emergency());
		if (i % 5 == 4) {
			host_long_press(OK);
		} else {
			host_click((hal_button_t)(i % 4));
		}
	}
	CHECK_EQ(host_load_max_duty(), 0);
	CHECK_STR(lcd_emu_first_violation(), "");
}

/* ---- a display that comes and goes --------------------------------------- */

TEST(a_display_connected_later_shows_the_present_screen)
{
	host_reset();
	host_lcd_set_present(false);
	app_init();
	host_run_ms(5000);
	host_click(PLUS); /* the device already works blind */
	host_lcd_set_present(true);
	CHECK(host_wait_text("CAP<", 2 * LCD_RETRY_MS));
	host_run_ms(100);
	CHECK_STR(lcd_emu_row(0), "BAT        CAP< ");
	CHECK_STR(lcd_emu_row(1), "IND        FREQ ");
	CHECK(lcd_emu_backlight());
	check_health();
}

TEST(a_test_survives_the_loss_of_the_display)
{
	host_boot();
	open_setup();
	host_long_press(OK);
	for (int i = 0; i < 10; i++) {
		host_lcd_set_present(false);
		host_run_ms(3000u + 137u * (uint32_t)i);
		CHECK(!load_is_off());
		host_lcd_set_present(true);
		host_run_ms(2 * LCD_RETRY_MS);
		CHECK(picture_is_good());
		CHECK(!load_is_off());
	}
	host_lcd_set_present(false);
	host_click(BACK);
	CHECK(load_is_off());
	check_health();
}

TEST(a_blocked_display_bus_neither_stops_buttons_nor_the_watchdog)
{
	host_boot();
	open_setup();
	host_i2c_fail(HAL_STATUS_TIMEOUT, HOST_FOREVER);
	host_long_press(OK);
	CHECK(!load_is_off());
	host_run_ms(20000);
	host_click(BACK);
	CHECK(load_is_off());
	host_i2c_fail(HAL_STATUS_OK, 0);
	host_run_ms(2 * LCD_RETRY_MS);
	CHECK(picture_is_good());
	check_health();
}

/* ---- random operation ---------------------------------------------------- */

static uint32_t s_random;

static uint32_t rnd(uint32_t limit)
{
	s_random ^= s_random << 13; /* xorshift32 */
	s_random ^= s_random >> 17;
	s_random ^= s_random << 5;
	return s_random % limit;
}

static struct {
	uint64_t ticks;
	bool pressed[HAL_BUTTON_COUNT];
	uint64_t changed_us[HAL_BUTTON_COUNT];
	uint64_t since_us[HAL_BUTTON_COUNT]; /* start of the present press */
	bool write_broken;    /* a bus write was cut short, maybe with EN high */
	bool load_on;
	uint64_t load_on_us;
	uint32_t tests;
	uint64_t seen;        /* bit per entry of s_pictures */
} s_monkey;

static void press(hal_button_t button, bool pressed)
{
	uint64_t now = host_now_us();

	if (s_monkey.pressed[button] == pressed) {
		return;
	}
	/* The device may miss a short release, then it sees one long press. */
	if (pressed && now - s_monkey.changed_us[button] > 100000u) {
		s_monkey.since_us[button] = now;
	}
	s_monkey.pressed[button] = pressed;
	s_monkey.changed_us[button] = now;
	host_button_set(button, pressed);
}

/* host_run_ms() with the load supervised after every single pass. */
static void supervise(uint32_t ms)
{
	uint64_t end = host_now_us() + (uint64_t)ms * 1000u;

	while (host_now_us() < end && test_failures == 0) {
		uint64_t next = host_now_us() + 1000u;
		uint64_t now;
		bool on;

		app_tick();
		s_monkey.ticks++;
		if (host_now_us() < next) {
			host_advance_us(next - host_now_us());
		}

		now = host_now_us();
		on = !load_is_off();
		if (on && !s_monkey.load_on) {
			s_monkey.load_on_us = now;
			s_monkey.tests++;
			if (!s_monkey.pressed[OK] || now - s_monkey.since_us[OK]
					< BTN_LONG_PRESS_MS * 1000u) {
				TEST_FAIL("load came on without a long OK");
			}
		}
		s_monkey.load_on = on;
		if (host_was_shoot_through()) {
			TEST_FAIL("load and charger on together");
		}
		if (host_charger_current_ma() > 0.0 && s_monkey.pressed[BACK]
				&& now - s_monkey.changed_us[BACK] > 200000u) {
			TEST_FAIL("BACK did not switch the charger off");
		}
		if (on && s_monkey.pressed[BACK]
				&& s_monkey.load_on_us < s_monkey.since_us[BACK]
				&& now - s_monkey.changed_us[BACK] > 200000u) {
			TEST_FAIL("BACK did not switch the load off");
		}
	}
}

static void change_the_parts(void)
{
	host_battery_t battery = host_battery_default();

	switch (rnd(8)) {
	case 0:
		host_battery_set_mv(rnd(4400));
		break;
	case 1:
	case 2:
		host_battery_set_mv(3050 + rnd(250));
		break;
	case 3:
		battery.capacity_mah = 0.2 + rnd(100) / 10.0;
		host_battery_set_model(&battery);
		break;
	case 4:
		host_cap_set_pf(pow(10.0, rnd(110) / 10.0) - 1.0);
		break;
	case 5:
		host_cap_set_short(rnd(4) == 0);
		host_cap_set_leak_ohm(rnd(3) == 0 ? pow(10.0, 1 + rnd(7)) : 0.0);
		break;
	default:
		host_freq_set_hz(rnd(5) == 0 ? 0.0 : pow(10.0, rnd(76) / 10.0));
		break;
	}
}

static void use_the_buttons(void)
{
	hal_button_t button = (hal_button_t)rnd(HAL_BUTTON_COUNT);
	hal_button_t other = (hal_button_t)rnd(HAL_BUTTON_COUNT);

	switch (rnd(12)) {
	case 0: /* contact noise */
		for (uint32_t i = rnd(10); i > 0; i--) {
			press(button, true);
			supervise(1 + rnd(12));
			press(button, false);
			supervise(1 + rnd(12));
		}
		break;
	case 1:
	case 2: /* long, more often OK than anything else */
		button = rnd(3) > 0 ? OK : button;
		press(button, true);
		supervise(1000 + rnd(2500));
		break;
	case 3:
		press(button, true);
		supervise(3000 + rnd(8000));
		break;
	case 4: /* two at once, overlapping in any way */
		press(button, true);
		supervise(rnd(100));
		press(other, true);
		supervise(rnd(3000));
		press(button, false);
		supervise(rnd(200));
		break;
	case 5:
		supervise(rnd(12000));
		break;
	default:
		press(button, true);
		supervise(25 + rnd(150));
		break;
	}
	press(button, false);
	press(other, false);
}

/* At rest: what is shown is well formed and agrees with the load. */
static void check_the_picture(void)
{
	kind_t shown;

	supervise(350);
	if (!picture_is_good()) {
		return;
	}
	s_monkey.seen |= 1ull << picture();
	shown = kind();
	if (!load_is_off() && shown != RUN_P0 && shown != RUN_ON) {
		/* The test may have ended or a page may have turned this moment. */
		supervise(150);
		shown = kind();
	}
	if (!load_is_off() && shown != RUN_P0 && shown != RUN_ON) {
		TEST_FAIL("load is on while showing \"%s\" / \"%s\"", lcd_emu_row(0),
				lcd_emu_row(1));
	}
	if (load_is_off() && shown == RUN_ON) {
		supervise(150);
		if (load_is_off() && kind() == RUN_ON) {
			TEST_FAIL("shows RUN with the load off");
		}
	}
}

/* Stop, leave the run screen, leave the setup, leave the menu; one more in
 * case a setting is being edited. */
static void go_home(void)
{
	for (int i = 0; i < 5; i++) {
		press(BACK, true);
		supervise(60);
		press(BACK, false);
		supervise(200);
	}
	if (!load_is_off() || host_charger_current_ma() > 0.0) {
		TEST_FAIL("load or charger is on after leaving");
	}
	if (kind() != HOME) {
		TEST_FAIL("BACK does not lead home but to \"%s\" / \"%s\"",
				lcd_emu_row(0), lcd_emu_row(1));
	}
}

static void tap(hal_button_t button)
{
	press(button, true);
	supervise(60);
	press(button, false);
	supervise(200);
}

/* Pure chance hardly ever finds the way into a discharge test, so go there
 * from the home menu. The random settings are kept, except that a cutoff
 * above any possible battery voltage is lowered. */
static void start_a_test(void)
{
	for (int i = 0; i < 4 && !host_screen_has("BAT<"); i++) {
		tap(PLUS);
	}
	tap(OK);
	if (!host_screen_has("Discharging<")) {
		tap(PLUS);
	}
	tap(OK);
	for (int i = 0; i < 5 && strncmp(lcd_emu_row(1), "CV:", 3) != 0; i++) {
		tap(PLUS);
	}
	if (!host_screen_has("M:")) {
		TEST_FAIL("no way into the discharge setup");
		return;
	}
	if (strtod(lcd_emu_row(1) + 3, NULL) > 3.2) {
		if (strchr(lcd_emu_row(1) + 11, '<') != NULL) {
			tap(MINUS);
		}
		tap(OK);
		for (int i = 0; i < 40
				&& strtod(lcd_emu_row(1) + 3, NULL) > 3.2; i++) {
			press(MINUS, true);
			supervise(700u + 500u * (uint32_t)(i < 20 ? i : 1));
			press(MINUS, false);
			supervise(200);
		}
	}
	if (rnd(4) == 0) {
		change_the_parts();
	} else {
		host_battery_set_mv(3300);
	}
	press(OK, true);
	supervise(BTN_LONG_PRESS_MS + rnd(500));
	press(OK, false);
	supervise(rnd(30000));
}

static void break_something(void)
{
	switch (rnd(7)) {
	case 0:
		host_lcd_set_present(rnd(2) == 0);
		break;
	case 1:
		host_i2c_fail(rnd(2) == 0 ? HAL_STATUS_ERROR : HAL_STATUS_TIMEOUT,
				rnd(200));
		break;
	case 2:
		s_monkey.write_broken = true;
		host_i2c_fail_after_bytes(rnd(40));
		break;
	case 3:
		host_adc_fail(HAL_ADC_BATTERY, rnd(2) == 0 ? HAL_STATUS_ERROR
				: HAL_STATUS_TIMEOUT, 1 + rnd(60));
		break;
	case 4:
		host_adc_fail(HAL_ADC_CAP, rnd(2) == 0 ? HAL_STATUS_ERROR
				: HAL_STATUS_TIMEOUT, 1 + rnd(60));
		break;
	case 5:
		host_set_unsupported((host_feature_t)rnd(HOST_FEATURE_COUNT), true);
		break;
	default:
		if (rnd(60) == 0) { /* rare: the load is dead from then on */
			host_load_fail(1 + rnd(3));
		}
		break;
	}
}

static void repair_everything(void)
{
	host_lcd_set_present(true);
	host_i2c_fail(HAL_STATUS_OK, 0);
	host_i2c_fail_after_bytes(HOST_FOREVER);
	host_adc_fail(HAL_ADC_BATTERY, HAL_STATUS_OK, 0);
	host_adc_fail(HAL_ADC_CAP, HAL_STATUS_OK, 0);
	host_load_fail(0);
	for (int i = 0; i < (int)HOST_FEATURE_COUNT; i++) {
		host_set_unsupported((host_feature_t)i, false);
	}
	supervise(2 * LCD_RETRY_MS + 200u);
}

#define MONKEY_TICKS 1000000u

static void monkey(uint32_t seed, bool with_failures)
{
	s_random = seed;
	if (with_failures) {
		host_boot();
	} else {
		/* Both counters wrap during the run. */
		host_reset_at(((1ull << 32) - 200000u) * 1000u);
		app_init();
		host_run_ms(300);
	}
	host_battery_set_mv(3200);

	for (uint32_t step = 1; s_monkey.ticks < MONKEY_TICKS
			&& test_failures == 0; step++) {
		if (rnd(6) == 0) {
			change_the_parts();
		}
		if (with_failures && rnd(4) == 0) {
			break_something();
		}
		use_the_buttons();
		if (!with_failures) {
			check_the_picture();
		}
		if (step % 40 == 0 && test_failures == 0) {
			repair_everything();
			go_home();
			if (test_failures == 0) {
				start_a_test();
			}
		}
		if (host_watchdog_longest_us() >= HAL_WATCHDOG_MIN_MS * 1000u
				|| (lcd_emu_violations() > 0 && !s_monkey.write_broken)) {
			check_health();
		}
	}
	if (test_failures > 0) {
		TEST_FAIL("seed %u after %llu ticks", (unsigned)seed,
				(unsigned long long)s_monkey.ticks);
	}
	/* Otherwise the run has proved nothing. */
	CHECK(s_monkey.tests > 0 || test_failures > 0);
	printf("     seed %u: %llu ticks, %u discharge tests, pictures %06x, "
			"watchdog gap %llu ms\n", (unsigned)seed,
			(unsigned long long)s_monkey.ticks, (unsigned)s_monkey.tests,
			(unsigned)s_monkey.seen,
			(unsigned long long)host_watchdog_longest_us() / 1000u);
}

#define MONKEY(seed) \
	TEST(monkey_##seed) { monkey(seed, false); } \
	TEST(monkey_with_failures_##seed) { monkey(seed * 7919u, true); }

MONKEY(1)
MONKEY(2)
MONKEY(3)
MONKEY(4)
MONKEY(5)
MONKEY(6)
