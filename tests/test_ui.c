/*
 * test_ui.c - every screen and setting, operated only through the buttons and
 * judged only by what the display shows
 */
#include <math.h>
#include "app.h"
#include "app_config.h"
#include "host_app.h"
#include "test.h"

#define PLUS HAL_BUTTON_PLUS
#define MINUS HAL_BUTTON_MINUS
#define OK HAL_BUTTON_OK
#define BACK HAL_BUTTON_BACK

/* ---- helpers ------------------------------------------------------------- */

static void check_health(void)
{
	CHECK(host_watchdog_started());
	CHECK(host_watchdog_longest_us() < HAL_WATCHDOG_MIN_MS * 1000u);
	CHECK_STR(lcd_emu_first_violation(), "");
	CHECK_EQ(host_load_duty(), 0);
}

static bool at_home(void)
{
	return strncmp(lcd_emu_row(0), "BAT", 3) == 0
			&& strncmp(lcd_emu_row(1), "IND", 3) == 0
			&& strncmp(lcd_emu_row(1) + 11, "FREQ", 4) == 0;
}

/* From the home menu into one of its entries. */
static void open_item(const char *selected)
{
	CHECK(at_home());
	for (int i = 0; i < 4 && !host_screen_has(selected); i++) {
		host_click(PLUS);
	}
	CHECK(host_screen_has(selected));
	host_click(OK);
}

static void open_setup(void)
{
	open_item("BAT<");
	host_click(PLUS);
	CHECK(host_screen_has("Discharging<"));
	host_click(OK);
	CHECK(host_screen_has("VBAT:"));
}

static void click_times(hal_button_t button, int count)
{
	while (count-- > 0) {
		host_click(button);
	}
}

/* The number behind label, -1 if the label is not visible. The decimal point
 * is skipped: "CV:03.00" is 300. */
static long number_after(const char *label)
{
	for (int row = 0; row < LCD_EMU_ROWS; row++) {
		const char *p = strstr(lcd_emu_row(row), label);
		long value = 0;

		if (p == NULL) {
			continue;
		}
		for (p += strlen(label); (*p >= '0' && *p <= '9') || *p == '.'; p++) {
			if (*p != '.') {
				value = value * 10 + (*p - '0');
			}
		}
		return value;
	}
	return -1;
}

/* "C: 100.00nF" -> 1e-7. NAN if the label or the unit is missing. */
static double si_after(const char *label, const char *unit)
{
	for (int row = 0; row < LCD_EMU_ROWS; row++) {
		const char *p = strstr(lcd_emu_row(row), label);
		char *end;
		double value;

		if (p == NULL) {
			continue;
		}
		value = strtod(p + strlen(label), &end);
		switch (*end) {
		case 'p': value *= 1e-12; break;
		case 'n': value *= 1e-9; break;
		case 'u': value *= 1e-6; break;
		case 'm': value *= 1e-3; break;
		case 'k': value *= 1e3; break;
		case 'M': value *= 1e6; break;
		case ' ': break;
		default: return NAN;
		}
		return strncmp(end + 1, unit, strlen(unit)) == 0 ? value : NAN;
	}
	return NAN;
}

#define CHECK_NEAR(actual, expected, relative) \
	do { \
		double near_a = (actual); \
		double near_e = (expected); \
		if (!(fabs(near_a - near_e) <= fabs(near_e) * (relative))) { \
			TEST_FAIL("%s is %g, expected %g", #actual, near_a, near_e); \
		} \
	} while (0)

/* ---- home and navigation ------------------------------------------------- */

TEST(home_cursor_visits_every_item_in_both_directions)
{
	static const char *const items[] = { "BAT<", "CAP<", "IND<", "FREQ<" };

	host_boot();
	for (int i = 0; i <= 4; i++) {
		CHECK(host_screen_has(items[i % 4]));
		host_click(PLUS);
	}
	for (int i = 5; i >= 0; i--) {
		CHECK(host_screen_has(items[i % 4]));
		host_click(MINUS);
	}
	check_health();
}

TEST(back_and_a_long_ok_do_nothing_on_the_home_menu)
{
	host_boot();
	host_click(BACK);
	CHECK(at_home());
	host_long_press(OK);
	CHECK(at_home());
	CHECK(host_screen_has("BAT<"));
	check_health();
}

TEST(back_leads_home_from_every_instrument)
{
	static const char *const items[][2] = {
		{ "BAT<", "Charging" }, { "CAP<", "C" },
		{ "IND<", "INDUCTANCE" }, { "FREQ<", "FREQUENCY" },
	};

	host_boot();
	for (int i = 0; i < 4; i++) {
		open_item(items[i][0]);
		CHECK(host_screen_has(items[i][1]));
		CHECK(!at_home());
		host_click(BACK);
		CHECK(at_home());
		CHECK(host_screen_has(items[i][0])); /* the cursor stayed there */
		CHECK(!host_freq_running());
	}
	check_health();
}

TEST(battery_menu_paths_in_and_out)
{
	host_boot();
	open_item("BAT<");
	CHECK_STR(lcd_emu_row(0), "Charging<       ");
	CHECK_STR(lcd_emu_row(1), "Discharging     ");

	host_click(OK);
	CHECK_STR(lcd_emu_row(0), "VBAT:03.20V     ");
	CHECK_STR(lcd_emu_row(1), "CV:04.20< T:05 h");
	host_click(BACK);
	CHECK(host_screen_has("Charging<"));

	host_click(MINUS);
	CHECK_STR(lcd_emu_row(0), "Charging        ");
	CHECK_STR(lcd_emu_row(1), "Discharging<    ");
	host_click(OK);
	CHECK_STR(lcd_emu_row(0), "VBAT:03.20V     ");
	CHECK_STR(lcd_emu_row(1), "CV:03.00<  M:CC ");
	host_click(BACK);
	CHECK(host_screen_has("Discharging<"));
	host_click(BACK);
	CHECK(at_home());
	check_health();
}

TEST(a_button_held_during_power_up_is_ignored_until_released)
{
	host_reset();
	for (int i = 0; i < (int)HAL_BUTTON_COUNT; i++) {
		host_button_set((hal_button_t)i, true);
	}
	app_init();
	host_run_ms(5000);
	CHECK(at_home());
	CHECK(host_screen_has("BAT<"));
	for (int i = 0; i < (int)HAL_BUTTON_COUNT; i++) {
		host_button_set((hal_button_t)i, false);
		host_run_ms(300);
		CHECK(at_home());
		CHECK(host_screen_has("BAT<"));
	}
	host_click(PLUS);
	CHECK(host_screen_has("CAP<"));
	check_health();
}

TEST(contact_bounce_is_one_step)
{
	host_boot();
	for (int i = 0; i < 6; i++) { /* chatter, always shorter than 20 ms */
		host_button_set(PLUS, true);
		host_run_ms(3);
		host_button_set(PLUS, false);
		host_run_ms(4);
	}
	host_run_ms(300);
	CHECK(host_screen_has("BAT<"));
	for (int i = 0; i < 6; i++) {
		host_button_set(PLUS, i % 2 == 0);
		host_run_ms(4);
	}
	host_click(PLUS);
	CHECK(host_screen_has("CAP<"));
	check_health();
}

/* ---- battery voltage ----------------------------------------------------- */

TEST(the_battery_voltage_is_live)
{
	host_boot();
	open_item("BAT<");
	host_click(OK);
	for (int mv = 0; mv <= 6000; mv += 150) {
		host_battery_set_mv(mv);
		host_run_ms(400);
		CHECK(labs(number_after("VBAT:") - mv / 10) <= 1);
	}
	host_adc_fail(HAL_ADC_BATTERY, HAL_STATUS_ERROR, HOST_FOREVER);
	host_run_ms(400);
	CHECK_STR(lcd_emu_row(0), "VBAT:ERROR      ");
	host_adc_fail(HAL_ADC_BATTERY, HAL_STATUS_OK, 0);
	host_run_ms(400);
	CHECK_STR(lcd_emu_row(0), "VBAT:06.00V     ");
	host_battery_set_raw(HAL_ADC_FULL_SCALE);
	host_run_ms(400);
	CHECK_STR(lcd_emu_row(0), "VBAT:TOO HIGH   ");
	check_health();
}

/* ---- discharge settings -------------------------------------------------- */

/* Position of each setting, counted in PLUS clicks from the first one. */
enum { CUTOFF = 0, MODE, LEVEL, K, C, START, SETTINGS };

TEST(the_settings_cursor_visits_every_setting)
{
	static const char *const row0[SETTINGS] = {
		"VBAT:03.20V     ", "VBAT:03.20V     ",
		"I(mA): 00500<   ", "I(mA): 00500    ", "I(mA): 00500    ",
		"VBAT:03.20V     ",
	};
	static const char *const row1[SETTINGS] = {
		"CV:03.00<  M:CC ", "CV:03.00   M:CC<",
		"K:1.100 C:01000 ", "K:1.100<C:01000 ", "K:1.100 C:01000<",
		"HOLD OK TO START",
	};

	host_boot();
	open_setup();
	for (int i = 0; i <= SETTINGS; i++) {
		CHECK_STR(lcd_emu_row(0), row0[i % SETTINGS]);
		CHECK_STR(lcd_emu_row(1), row1[i % SETTINGS]);
		host_click(PLUS);
	}
	for (int i = SETTINGS + 1; i >= 0; i--) {
		CHECK_STR(lcd_emu_row(0), row0[i % SETTINGS]);
		CHECK_STR(lcd_emu_row(1), row1[i % SETTINGS]);
		host_click(MINUS);
	}
	check_health();
}

/* Edits one numeric setting in every way, starting from power-up. */
static void check_setting(int item, bool cp, const char *label, long initial,
		long min, long max)
{
	long previous, slow, medium, fast;

	host_boot();
	open_setup();
	if (cp) {
		click_times(PLUS, MODE);
		host_click(OK);
		host_click(PLUS);
		host_click(OK);
		click_times(PLUS, item - MODE);
	} else {
		click_times(PLUS, item);
	}
	CHECK_EQ(number_after(label), initial);

	host_click(OK);
	host_click(PLUS);
	CHECK_EQ(number_after(label), initial + 1);
	click_times(MINUS, 2);
	CHECK_EQ(number_after(label), initial - 1);

	/* Held: nothing more at first, then repeats that get faster. */
	previous = number_after(label);
	host_button_set(PLUS, true);
	host_run_ms(BTN_REPEAT_START_MS - 150u);
	CHECK_EQ(number_after(label), previous + 1);
	host_run_ms(1650);
	previous = number_after(label);
	host_run_ms(400);
	slow = number_after(label) - previous;
	host_run_ms(1100);
	previous = number_after(label);
	host_run_ms(400);
	medium = number_after(label) - previous;
	host_run_ms(2600);
	previous = number_after(label);
	host_run_ms(400);
	fast = number_after(label) - previous;
	CHECK(slow >= 3 && slow <= 5);
	CHECK(medium > slow * 5);
	CHECK(fast > medium * 5);

	/* The limits hold and do not wrap around. */
	host_run_ms((uint32_t)(max - initial) + 5000u);
	CHECK_EQ(number_after(label), max);
	host_button_set(PLUS, false);
	host_run_ms(300);
	CHECK_EQ(number_after(label), max);
	host_click(PLUS);
	CHECK_EQ(number_after(label), max);
	host_click(MINUS);
	CHECK_EQ(number_after(label), max - 1);
	host_hold(MINUS, (uint32_t)(max - min) + 10000u);
	CHECK_EQ(number_after(label), min);
	host_click(MINUS);
	CHECK_EQ(number_after(label), min);
	host_click(PLUS);
	CHECK_EQ(number_after(label), min + 1);

	/* BACK ends editing and keeps the value; now PLUS moves the cursor. */
	host_click(BACK);
	CHECK_EQ(number_after(label), min + 1);
	host_click(PLUS);
	host_click(MINUS);
	CHECK_EQ(number_after(label), min + 1);

	/* It survives a trip to the home menu. */
	click_times(BACK, 2);
	CHECK(at_home());
	host_click(OK);
	host_click(OK);
	CHECK_EQ(number_after(label), min + 1);
	check_health();
}

TEST(edit_cutoff)
{
	check_setting(CUTOFF, false, "CV:", BAT_DEFAULT_CUTOFF_CV,
			BAT_CUTOFF_MIN_CV, BAT_CUTOFF_MAX_CV);
}

TEST(edit_current)
{
	check_setting(LEVEL, false, "I(mA): ", BAT_DEFAULT_I_MA, 1, BAT_I_MAX_MA);
}

TEST(edit_power)
{
	check_setting(LEVEL, true, "P(mW): ", BAT_DEFAULT_P_MW, 1, BAT_P_MAX_MW);
}

TEST(edit_k)
{
	check_setting(K, false, "K:", BAT_DEFAULT_K, 1, 9999);
}

TEST(edit_c)
{
	check_setting(C, false, "C:", BAT_DEFAULT_C, 0, HAL_LOAD_DUTY_MAX);
}

TEST(the_mode_selects_current_or_power)
{
	host_boot();
	open_setup();
	host_click(PLUS);
	host_click(OK);
	host_click(PLUS);
	CHECK(host_screen_has("M:CP"));
	host_click(MINUS);
	CHECK(host_screen_has("M:CC"));
	host_hold(PLUS, 4000); /* one press is one change, however long */
	CHECK(host_screen_has("M:CP"));
	host_click(OK);
	host_click(PLUS);
	CHECK_STR(lcd_emu_row(0), "P(mW): 01000<   ");
	host_click(MINUS);
	host_click(OK);
	host_click(PLUS);
	host_click(OK);
	host_click(PLUS);
	CHECK_STR(lcd_emu_row(0), "I(mA): 00500<   ");
	check_health();
}

TEST(the_cursor_blinks_only_while_editing)
{
	host_boot();
	open_setup();
	for (int editing = 0; editing <= 1; editing++) {
		int on = 0;
		int off = 0;

		for (int i = 0; i < 40; i++) {
			host_run_ms(100);
			if (host_screen_has("CV:03.00<")) {
				on++;
			} else {
				CHECK(host_screen_has("CV:03.00 "));
				off++;
			}
		}
		CHECK(on > 0);
		CHECK_EQ(off > 0, editing);
		host_click(OK);
	}
	check_health();
}

/* ---- capacitance --------------------------------------------------------- */

TEST(capacitance_readings)
{
	static const double picofarads[] = { 100, 4700, 100e3, 2.2e6, 100e6, 1e9 };

	host_boot();
	open_item("CAP<");
	for (int i = 0; i < 6; i++) {
		host_cap_set_pf(picofarads[i]);
		host_run_ms(20000);
		CHECK_EQ(host_screen_has("OK=ZERO"), i == 0);
		CHECK_EQ(host_screen_has("ESR:"), i >= 4);
		CHECK_NEAR(si_after("C: ", "F"), picofarads[i] * 1e-12, 0.02);
	}
	host_click(BACK);
	CHECK(at_home());
	CHECK_EQ(host_cap_drive_state(), HAL_CAP_OFF);
	check_health();
}

TEST(ok_zeroes_the_stray_capacitance)
{
	host_boot();
	host_cap_set_stray_pf(60);
	open_item("CAP<");
	host_run_ms(2000);
	CHECK_NEAR(si_after("C: ", "F"), 60e-12, 0.05);
	host_click(OK);
	host_run_ms(1000);
	CHECK(si_after("C: ", "F") < 2e-12);
	host_cap_set_pf(330);
	host_run_ms(1000);
	CHECK_NEAR(si_after("C: ", "F"), 330e-12, 0.02);

	/* A real part must not be taken for stray capacitance. */
	host_cap_set_pf(100e3);
	host_run_ms(3000);
	host_click(OK);
	host_run_ms(3000);
	CHECK_NEAR(si_after("C: ", "F"), 100e-9, 0.02);
	check_health();
}

TEST(capacitance_problems_are_named)
{
	host_boot();
	host_cap_set_short(true);
	open_item("CAP<");
	CHECK(host_wait_text("OVER RANGE", 30000));
	host_cap_set_short(false);
	host_cap_set_pf(500);
	CHECK(host_wait_text("OK=ZERO", 30000));
	host_cap_hold_raw(4095);
	CHECK(host_wait_text("DISCHARGE FIRST", 90000));
	CHECK_STR(lcd_emu_row(0), "CAP IS CHARGED  ");
	host_cap_hold_raw(-1);
	CHECK(host_wait_text("OK=ZERO", 90000));
	host_adc_fail(HAL_ADC_CAP, HAL_STATUS_TIMEOUT, HOST_FOREVER);
	CHECK(host_wait_text("ADC ERROR", 30000));
	host_adc_fail(HAL_ADC_CAP, HAL_STATUS_OK, 0);
	CHECK(host_wait_text("OK=ZERO", 30000));
	host_click(BACK);
	CHECK(at_home());
	check_health();
}

/* cap_meter.h: OVER_RANGE is "too large, shorted or leaky". */
TEST(a_resistor_instead_of_a_capacitor_gets_a_verdict)
{
	host_boot();
	host_cap_set_leak_ohm(100e3);
	open_item("CAP<");
	host_run_ms(30000);
	CHECK(!host_screen_has("MEASURING"));
	host_click(BACK);
	CHECK(at_home());
	check_health();
}

/* ---- inductance and frequency -------------------------------------------- */

/* f = 1 / (2 pi sqrt(L C)) with the reference capacitor */
static double coil_hz(double henry)
{
	return 1.0 / (2.0 * 3.14159265358979 * sqrt(henry
			* (double)IND_REF_CAP_PF * 1e-12));
}

TEST(inductance_readings)
{
	static const double henry[] = { 10e-6, 100e-6, 4.7e-3, 1.0 };

	host_boot();
	for (int i = 0; i < 4; i++) {
		host_freq_set_hz(coil_hz(henry[i]));
		open_item("IND<");
		host_run_ms(10000);
		CHECK_NEAR(si_after("L: ", "H"), henry[i], 0.01);
		CHECK_NEAR(si_after("F: ", "Hz"), coil_hz(henry[i]), 0.01);
		host_click(BACK);
	}
	CHECK(at_home());
	check_health();
}

TEST(a_coil_fitted_after_opening_the_screen_is_found)
{
	host_boot();
	open_item("IND<");
	CHECK(host_wait_text("NO COIL", 10000));
	host_freq_set_hz(coil_hz(100e-6)); /* 503 kHz */
	host_run_ms(20000);
	CHECK_NEAR(si_after("L: ", "H"), 100e-6, 0.01);
	host_freq_set_hz(0);
	CHECK(host_wait_text("NO COIL", 10000));
	check_health();
}

TEST(frequency_readings)
{
	static const double hertz[] = { 5, 50, 1234.567, 9000, 20e3, 150e3, 1e6 };

	host_boot();
	for (int i = 0; i < 7; i++) {
		host_freq_set_hz(hertz[i]);
		open_item("FREQ<");
		host_run_ms(10000);
		CHECK_STR(lcd_emu_row(0), "FREQUENCY       ");
		CHECK(host_screen_has(" Hz"));
		CHECK_NEAR(strtod(lcd_emu_row(1) + 3, NULL), hertz[i], 0.001);
		host_click(BACK);
	}
	CHECK(at_home());
	check_health();
}

TEST(a_signal_applied_after_opening_the_screen_is_found)
{
	static const double hertz[] = { 1000, 100e3, 1e6 };

	host_boot();
	open_item("FREQ<");
	for (int i = 0; i < 3; i++) {
		host_freq_set_hz(0);
		CHECK(host_wait_text("NO SIGNAL", 10000));
		host_freq_set_hz(hertz[i]);
		host_run_ms(20000);
		CHECK_NEAR(strtod(lcd_emu_row(1) + 3, NULL), hertz[i], 0.001);
	}
	check_health();
}

/* ---- features the board does not have ------------------------------------ */

TEST(missing_instruments_say_not_available)
{
	host_boot();
	host_set_unsupported(HOST_FEATURE_ADC_CAP, true);
	host_set_unsupported(HOST_FEATURE_CAP_DRIVE, true);
	host_set_unsupported(HOST_FEATURE_FREQ_COUNT, true);
	host_set_unsupported(HOST_FEATURE_FREQ_PERIOD, true);
	for (int i = 0; i < 3; i++) {
		static const char *const items[] = { "CAP<", "IND<", "FREQ<" };

		open_item(items[i]);
		CHECK(host_wait_text("NOT AVAILABLE", 5000));
		host_click(BACK);
		CHECK(at_home());
	}
	check_health();
}

/* hal.h promises the same for a board without the electronic load. */
TEST(a_missing_load_says_not_available)
{
	host_boot();
	host_set_unsupported(HOST_FEATURE_LOAD, true);
	open_setup();
	host_long_press(OK);
	CHECK(host_screen_has("NOT AVAILABLE"));
	host_click(BACK);
	host_click(BACK);
	host_click(BACK);
	CHECK(at_home());
	check_health();
}

TEST(a_missing_battery_input_says_not_available)
{
	host_boot();
	host_set_unsupported(HOST_FEATURE_ADC_BATTERY, true);
	open_item("BAT<");
	host_click(OK);
	CHECK(host_screen_has("VBAT:NONE"));
	host_long_press(OK);
	CHECK(host_screen_has("NOT AVAILABLE"));
	host_click(BACK);
	host_click(BACK);
	host_click(BACK);
	CHECK(at_home());
	check_health();
}

/* ---- charging and ESR through the user interface ------------------------- */

TEST(charging_from_the_menu)
{
	host_battery_t cell = host_battery_default();

	host_boot();
	cell.full_mv = 3700;
	cell.empty_mv = 2700;
	host_battery_set_model(&cell);
	open_item("BAT<");
	host_click(OK);
	click_times(PLUS, 3);
	CHECK_STR(lcd_emu_row(1), "HOLD OK TO START");
	host_long_press(OK);
	host_run_ms(20000);
	CHECK(fabs(host_charger_current_ma() - 500.0) < 1.0);
	if (host_screen_has("mAh:")) {
		host_click(PLUS);
	}
	CHECK_STR(lcd_emu_row(0), "I:00500mA    CC ");
	CHECK_STR(lcd_emu_row(1), "T: 25C          ");
	CHECK_EQ(host_load_max_duty(), 0);
	host_click(BACK);
	CHECK_EQ(host_charger_duty(), 0);
	CHECK(host_screen_has("STOPPED"));
	click_times(BACK, 3);
	CHECK(at_home());
	check_health();
}

TEST(charger_does_not_start_without_a_temperature_sensor)
{
	host_boot();
	host_battery_set_mv(3700);
	host_temperature_set(NAN);
	open_item("BAT<");
	host_click(OK);
	host_long_press(OK);
	CHECK_STR(lcd_emu_row(1), "TEMP. / NO NTC  ");
	CHECK_EQ(host_charger_max_duty(), 0);
	check_health();
}

TEST(esr_readings)
{
	static const double ohms[] = { 0.0, 0.1, 1.0, 10.0 };

	for (int i = 0; i < 4; i++) {
		host_boot();
		host_cap_set_pf(470e6);
		host_cap_set_esr_ohm(ohms[i]);
		open_item("CAP<");
		CHECK(host_wait_text("ESR:", 60000));
		host_run_ms(200); /* until all of it is drawn */
		CHECK(fabs((double)number_after("ESR:") / 100.0 - ohms[i])
				<= 0.03 + 0.03 * ohms[i]);
		check_health();
	}
}
