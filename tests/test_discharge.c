/*
 * test_discharge.c - battery capacity test: accuracy, limits, safe endings
 *
 * Expected charge and energy come from the simulated battery, which integrates
 * the true current itself, or from plain I * t arithmetic.
 */
#include <math.h>
#include "app_config.h"
#include "battery.h"
#include "discharge.h"
#include "host_app.h"
#include "test.h"

#define HOUR_MS 3600000u
/* Smallest current change the PWM can make with the default calibration. */
#define STEP_MA (10000.0 / BAT_DEFAULT_K)

static double s_true_mwh; /* integrated by run_ms() */

static void check_near(const char *what, double actual, double expected,
		double tolerance)
{
	if (!(fabs(actual - expected) <= tolerance)) {
		TEST_FAIL("%s is %g, expected %g +- %g", what, actual, expected,
				tolerance);
	}
}

static discharge_config_t config_cc(uint16_t i_ma)
{
	return (discharge_config_t){ .mode = DISCHARGE_CC, .i_set_ma = i_ma,
			.p_set_mw = 1, .cutoff_cv = 300, .k = BAT_DEFAULT_K,
			.c = BAT_DEFAULT_C };
}

static discharge_config_t config_cp(uint16_t p_mw)
{
	discharge_config_t config = config_cc(1);

	config.mode = DISCHARGE_CP;
	config.p_set_mw = p_mw;
	return config;
}

static void setup_at(uint64_t start_us)
{
	host_reset_at(start_us);
	CHECK_EQ(hal_init(), HAL_STATUS_OK);
	s_true_mwh = 0.0;
}

static void setup(void)
{
	setup_at(0);
}

static discharge_state_t start(discharge_config_t config)
{
	return discharge_start(&config, hal_millis());
}

static discharge_state_t state(void)
{
	return discharge_status()->state;
}

/* Main loop with step_ms between two passes, until ms are over or the test
 * ends. The passes themselves take time too, so go by the clock. */
static void run_ms(uint32_t ms, uint32_t step_ms)
{
	uint64_t end = host_now_us() + ms * 1000ull;

	while (host_now_us() < end && state() == DISCHARGE_RUNNING) {
		uint64_t begin = host_now_us();
		double mw = host_battery_mv() * host_load_current_ma() / 1000.0;

		host_advance_ms(step_ms);
		discharge_tick(hal_millis());
		s_true_mwh += mw * (double)(host_now_us() - begin) / 3.6e9;
	}
}

/* No current can flow: duty 0, or the pin latched low. */
static bool load_is_off(void)
{
	return host_load_duty() == 0 || host_load_emergency();
}

/* A test has ended: load off, reported so, and it stays like that. */
static void check_ended(discharge_state_t expected)
{
	discharge_status_t before = *discharge_status();

	CHECK_EQ(before.state, expected);
	CHECK(load_is_off());
	CHECK_EQ(before.i_ma, 0);
	for (int i = 0; i < 100; i++) {
		host_advance_ms(100);
		discharge_tick(hal_millis());
	}
	CHECK(load_is_off());
	CHECK_EQ(state(), expected);
	CHECK_EQ(discharge_status()->mah, before.mah);
	CHECK_EQ(discharge_status()->mwh, before.mwh);
	CHECK_EQ(discharge_status()->elapsed_ms, before.elapsed_ms);
}

/* ---- voltage ------------------------------------------------------------- */

TEST(voltage_is_scaled_and_rounded)
{
	setup();
	for (uint32_t raw = 0; raw <= HAL_ADC_FULL_SCALE; raw++) {
		uint32_t mv = 0;
		long expected = lround(raw * 3000.0 * BAT_DIVIDER_NUM
				/ BAT_DIVIDER_DEN / HAL_ADC_FULL_SCALE);

		host_battery_set_raw((uint16_t)raw);
		CHECK_EQ(battery_read_mv(&mv), raw >= BAT_SATURATED_RAW
				? BATTERY_READ_TOO_HIGH : BATTERY_READ_OK);
		CHECK_EQ(mv, expected);
	}
}

TEST(voltage_reports_an_adc_failure)
{
	uint32_t mv;

	setup();
	host_adc_fail(HAL_ADC_BATTERY, HAL_STATUS_ERROR, 1);
	CHECK_EQ(battery_read_mv(&mv), BATTERY_READ_FAILED);
	CHECK_EQ(battery_read_mv(&mv), BATTERY_READ_OK);
	CHECK(labs((long)mv - 3200) <= 1);
}

/* ---- accuracy ------------------------------------------------------------ */

TEST(cc_charge_and_energy_at_fixed_voltage)
{
	setup();
	CHECK_EQ(start(config_cc(500)), DISCHARGE_RUNNING);
	run_ms(6 * HOUR_MS, 10);
	CHECK_EQ(state(), DISCHARGE_RUNNING);
	CHECK_EQ(discharge_status()->i_ma, 500);
	/* 500 mA * 6 h; the sample in progress may still be missing */
	check_near("mAh", discharge_status()->mah, 3000, 1);
	check_near("mWh", discharge_status()->mwh, 3000 * 3.2, 1);
	check_near("ms", discharge_status()->elapsed_ms, 6.0 * HOUR_MS, 100);
}

TEST(cc_maximum_current_for_many_hours)
{
	setup();
	CHECK_EQ(start(config_cc(20000)), DISCHARGE_RUNNING);
	/* whatever the power limit allows must be counted without overflow */
	double true_ma = floor((host_load_duty() - BAT_DEFAULT_C) * 1e7
			/ BAT_DEFAULT_K) / 1000.0;
	run_ms(100 * HOUR_MS, 100);
	double hours = discharge_status()->elapsed_ms / (double)HOUR_MS;
	check_near("mAh", discharge_status()->mah, hours * true_ma, 1.5);
	check_near("mWh", discharge_status()->mwh, 3.2 * hours * true_ma, 3);
}

TEST(cc_agrees_with_the_battery_down_to_cutoff)
{
	host_battery_t battery = host_battery_default();

	setup();
	battery.capacity_mah = 2500;
	host_battery_set_model(&battery);
	CHECK_EQ(start(config_cc(500)), DISCHARGE_RUNNING);
	run_ms(20 * HOUR_MS, 10);
	check_near("mAh", discharge_status()->mah, host_battery_drawn_mah(), 2);
	/* the voltage is known to 10 mV, so to 0.16 % on average */
	check_near("mWh", discharge_status()->mwh, s_true_mwh,
			2 + s_true_mwh * 0.003);
	CHECK(discharge_status()->mah > 1000);
	check_ended(DISCHARGE_DONE);
}

TEST(cp_agrees_with_the_battery_down_to_cutoff)
{
	host_battery_t battery = host_battery_default();
	double hours, mean_ma;

	setup();
	battery.capacity_mah = 2500;
	host_battery_set_model(&battery);
	CHECK_EQ(start(config_cp(5000)), DISCHARGE_RUNNING);
	run_ms(20 * HOUR_MS, 10);
	hours = discharge_status()->elapsed_ms / (double)HOUR_MS;
	mean_ma = host_battery_drawn_mah() / hours;
	/* What is shown is what was drawn, not what was asked for. */
	check_near("mWh", discharge_status()->mwh, s_true_mwh,
			2 + s_true_mwh * 0.002);
	check_near("mAh", discharge_status()->mah, host_battery_drawn_mah(), 2);
	check_near("true mWh", s_true_mwh, 5000 * hours,
			2 + s_true_mwh * (STEP_MA / mean_ma + 0.003));
	CHECK(discharge_status()->mah > 1000);
	check_ended(DISCHARGE_DONE);
}

TEST(cp_raises_the_current_as_the_voltage_falls)
{
	setup();
	host_battery_set_mv(3300);
	CHECK_EQ(start(config_cp(3300)), DISCHARGE_RUNNING);
	CHECK_EQ(discharge_status()->i_ma, 1000);
	host_battery_set_mv(3000);
	run_ms(200, 1);
	CHECK_EQ(discharge_status()->i_ma, 1100);
	CHECK_EQ(host_load_duty(), 1100 * 1100 / 10000 + 1000);
}

TEST(irregular_passes_lose_no_time)
{
	uint32_t steps[] = { 1, 3, 700, 99, 101, 100, 2500, 17 };
	uint32_t pass = 0;
	double total;

	setup();
	CHECK_EQ(start(config_cc(1000)), DISCHARGE_RUNNING);
	while (host_now_us() < 10ull * HOUR_MS * 1000u) {
		uint32_t step = steps[pass++ % 8];

		run_ms(step, step);
	}
	total = (double)host_now_us() / 1000.0;
	check_near("ms", discharge_status()->elapsed_ms, total, 100);
	check_near("mAh", discharge_status()->mah, total / 3600.0, 1);
}

TEST(stopping_counts_the_last_fraction)
{
	setup();
	CHECK_EQ(start(config_cc(20000)), DISCHARGE_RUNNING);
	run_ms(1000, 100);
	host_advance_ms(99);
	discharge_stop(hal_millis());
	check_near("ms", discharge_status()->elapsed_ms,
			(double)host_now_us() / 1000.0, 1);
	check_ended(DISCHARGE_STOPPED);
}

/* ---- duty ---------------------------------------------------------------- */

/* Formula of the first firmware, convertTo12bit(): k * I / 10000 + c, at most
 * 4095. */
static uint32_t original_duty(uint32_t i_ma, uint32_t k, uint32_t c)
{
	uint32_t duty = k * i_ma / 10000u + c;

	return duty > 4095u ? 4095u : duty;
}

TEST(duty_matches_the_original_formula)
{
	const uint16_t currents[] = { 100, 499, 500, 1234, 5000, 9999, 18000 };
	const uint16_t ks[] = { 100, 1100, 1375, 9999 };
	const uint16_t cs[] = { 0, 1000, 3000 };

	setup();
	for (size_t i = 0; i < 7; i++) {
		for (size_t k = 0; k < 4; k++) {
			for (size_t c = 0; c < 3; c++) {
				discharge_config_t config = config_cc(currents[i]);
				uint32_t duty = original_duty(currents[i], ks[k], cs[c]);

				config.k = ks[k];
				config.c = cs[c];
				CHECK_EQ(start(config), DISCHARGE_RUNNING);
				/* at full scale the reduced current may round down a step */
				if (duty == 4095u) {
					CHECK(host_load_duty() == 4095u
							|| host_load_duty() == 4094u);
				} else {
					CHECK_EQ(host_load_duty(), duty);
				}
				discharge_stop(hal_millis());
				CHECK_EQ(host_load_duty(), 0);
			}
		}
	}
}

TEST(limited_current_is_what_gets_counted)
{
	discharge_config_t config = config_cc(10000);
	double possible = (4095.0 - 4000.0) * 10000.0 / 1100.0; /* 863.6 mA */

	setup();
	config.c = 4000;
	CHECK_EQ(start(config), DISCHARGE_RUNNING);
	check_near("mA", discharge_status()->i_ma, possible, 1);
	CHECK(host_load_duty() <= HAL_LOAD_DUTY_MAX);
	run_ms(10 * HOUR_MS, 100);
	check_near("mAh", discharge_status()->mah, possible * 10, 10);
}

TEST(current_rating_is_respected)
{
	discharge_config_t config = config_cc(65535);

	setup();
	config.k = 100; /* the PWM alone would allow far more */
	config.c = 0;
	CHECK_EQ(start(config), DISCHARGE_RUNNING);
	CHECK(discharge_status()->i_ma <= BAT_I_MAX_MA);
	CHECK(host_load_max_duty() <= BAT_I_MAX_MA * 100u / 10000u);
	discharge_stop(hal_millis());

	config = config_cp(60000);
	config.k = 100;
	config.c = 0;
	config.cutoff_cv = 50;
	host_battery_set_mv(1000); /* 60 A wanted */
	CHECK_EQ(start(config), DISCHARGE_RUNNING);
	CHECK(discharge_status()->i_ma <= BAT_I_MAX_MA);
}

/* app_config.h: BAT_P_MAX_MW is the rating of the current sink. */
TEST(power_rating_is_respected_in_cc)
{
	setup();
	host_battery_set_mv(3300);
	CHECK_EQ(start(config_cc(20000)), DISCHARGE_RUNNING);
	CHECK(discharge_status()->i_ma * 3.3 <= BAT_P_MAX_MW);
}

/* 5 mA is less than one PWM step: duty == c, which is no current at all. */
TEST(no_charge_is_counted_when_none_can_flow)
{
	host_battery_t battery = host_battery_default();

	setup();
	host_battery_set_model(&battery);
	(void)start(config_cc(5));
	run_ms(10 * HOUR_MS, 100);
	check_near("mAh", discharge_status()->mah, host_battery_drawn_mah(), 1);
}

/* ---- cutoff -------------------------------------------------------------- */

TEST(cutoff_needs_consecutive_low_samples)
{
	setup();
	CHECK_EQ(start(config_cc(500)), DISCHARGE_RUNNING);
	for (int i = 0; i < 20; i++) {
		host_battery_set_mv(2900);
		run_ms((BAT_CUTOFF_SAMPLES - 1) * 100, 100);
		CHECK_EQ(state(), DISCHARGE_RUNNING);
		host_battery_set_mv(3200);
		run_ms(100, 100);
		CHECK_EQ(state(), DISCHARGE_RUNNING);
	}
	host_battery_set_mv(2900);
	run_ms(BAT_CUTOFF_SAMPLES * 100, 100);
	check_ended(DISCHARGE_DONE);
}

TEST(voltage_equal_to_cutoff_keeps_running)
{
	setup();
	CHECK_EQ(start(config_cc(500)), DISCHARGE_RUNNING);
	host_battery_set_mv(3000);
	run_ms(5000, 10);
	CHECK_EQ(discharge_status()->v_cv, 300);
	CHECK_EQ(state(), DISCHARGE_RUNNING);
	host_battery_set_mv(2990);
	run_ms(1000, 10);
	check_ended(DISCHARGE_DONE);
}

TEST(battery_removed_ends_the_test)
{
	for (int cp = 0; cp < 2; cp++) {
		uint16_t duty;

		setup();
		CHECK_EQ(start(cp ? config_cp(1000) : config_cc(500)),
				DISCHARGE_RUNNING);
		duty = host_load_max_duty();
		host_battery_set_mv(0);
		run_ms(1000, 1);
		check_ended(DISCHARGE_DONE);
		CHECK_EQ(host_load_max_duty(), duty); /* CP must not run away */
	}
}

/* ---- refusals ------------------------------------------------------------ */

static void check_refused(discharge_config_t config,
		discharge_state_t expected)
{
	CHECK_EQ(start(config), expected);
	CHECK_EQ(host_load_max_duty(), 0);
	CHECK_EQ(discharge_status()->mah, 0);
	check_ended(expected);
}

TEST(refuses_a_battery_below_cutoff)
{
	setup();
	host_battery_set_mv(2990);
	check_refused(config_cc(500), DISCHARGE_REFUSED_LOW);
	check_refused(config_cp(1000), DISCHARGE_REFUSED_LOW);
	host_battery_set_mv(0);
	check_refused(config_cc(500), DISCHARGE_REFUSED_LOW);
	host_battery_set_mv(3000); /* exactly at cutoff is allowed */
	CHECK_EQ(start(config_cc(500)), DISCHARGE_RUNNING);
}

TEST(refuses_no_battery_even_without_cutoff)
{
	discharge_config_t config = config_cp(1000);

	setup();
	host_battery_set_mv(0);
	config.cutoff_cv = 0;
	check_refused(config, DISCHARGE_REFUSED_LOW);
}

TEST(refuses_an_unusable_configuration)
{
	discharge_config_t config;

	setup();
	check_refused(config_cc(0), DISCHARGE_REFUSED_CONFIG);
	check_refused(config_cp(0), DISCHARGE_REFUSED_CONFIG);
	config = config_cc(500);
	config.k = 0;
	check_refused(config, DISCHARGE_REFUSED_CONFIG);
	config = config_cc(500);
	config.c = 4095;
	check_refused(config, DISCHARGE_REFUSED_CONFIG);
	config.c = 65535;
	check_refused(config, DISCHARGE_REFUSED_CONFIG);
}

TEST(starting_twice_keeps_the_running_test)
{
	setup();
	CHECK_EQ(start(config_cc(500)), DISCHARGE_RUNNING);
	run_ms(2 * HOUR_MS, 100);
	CHECK_EQ(start(config_cc(9000)), DISCHARGE_RUNNING);
	CHECK_EQ(discharge_status()->i_ma, 500);
	CHECK(discharge_status()->mah >= 999);
}

TEST(a_new_test_starts_from_zero)
{
	setup();
	CHECK_EQ(start(config_cc(500)), DISCHARGE_RUNNING);
	run_ms(2 * HOUR_MS, 100);
	discharge_stop(hal_millis());
	host_advance_ms(HOUR_MS);
	CHECK_EQ(start(config_cc(500)), DISCHARGE_RUNNING);
	CHECK_EQ(discharge_status()->mah, 0);
	CHECK_EQ(discharge_status()->mwh, 0);
	run_ms(HOUR_MS, 100);
	check_near("mAh", discharge_status()->mah, 500, 1);
}

TEST(stop_without_a_test_is_harmless)
{
	setup();
	discharge_stop(hal_millis());
	discharge_tick(hal_millis());
	CHECK_EQ(state(), DISCHARGE_IDLE);
	CHECK_EQ(host_load_max_duty(), 0);
}

/* ---- failures ------------------------------------------------------------ */

TEST(adc_failure_at_start)
{
	setup();
	host_adc_fail(HAL_ADC_BATTERY, HAL_STATUS_TIMEOUT, HOST_FOREVER);
	check_refused(config_cc(500), DISCHARGE_FAULT_ADC);
}

TEST(adc_failure_during_a_test)
{
	hal_status_t kinds[] = { HAL_STATUS_ERROR, HAL_STATUS_TIMEOUT };

	for (int i = 0; i < 4; i++) {
		setup();
		CHECK_EQ(start(i & 1 ? config_cp(1000) : config_cc(500)),
				DISCHARGE_RUNNING);
		run_ms(5000, 1);
		host_adc_fail(HAL_ADC_BATTERY, kinds[i / 2], HOST_FOREVER);
		run_ms(1000, 1);
		check_ended(DISCHARGE_FAULT_ADC);
		CHECK_EQ(host_load_duty(), 0);
	}
}

TEST(a_single_adc_failure_is_tolerated)
{
	setup();
	CHECK_EQ(start(config_cc(1000)), DISCHARGE_RUNNING);
	for (int i = 0; i < 360; i++) {
		host_adc_fail(HAL_ADC_BATTERY, HAL_STATUS_ERROR, 1);
		run_ms(10000, 100);
	}
	CHECK_EQ(state(), DISCHARGE_RUNNING);
	check_near("mAh", discharge_status()->mah,
			1000.0 * discharge_status()->elapsed_ms / HOUR_MS, 1);
}

TEST(load_failure_at_start)
{
	setup();
	host_load_fail(1);
	check_refused(config_cc(500), DISCHARGE_FAULT_LOAD);
	host_load_fail(HOST_FOREVER);
	check_refused(config_cc(500), DISCHARGE_FAULT_LOAD);
	CHECK(host_load_emergency());
}

TEST(load_not_supported)
{
	setup();
	host_set_unsupported(HOST_FEATURE_LOAD, true);
	check_refused(config_cc(500), DISCHARGE_UNSUPPORTED);
	CHECK(!host_load_emergency());
}

TEST(load_failure_during_a_test)
{
	uint32_t counts[] = { 1, 2, HOST_FOREVER };

	for (int i = 0; i < 3; i++) {
		setup();
		CHECK_EQ(start(config_cp(1000)), DISCHARGE_RUNNING);
		run_ms(1000, 1);
		host_load_fail(counts[i]);
		run_ms(1000, 1);
		check_ended(DISCHARGE_FAULT_LOAD);
	}
}

TEST(load_stuck_on_at_every_kind_of_ending)
{
	for (int ending = 0; ending < 3; ending++) {
		setup();
		CHECK_EQ(start(config_cc(500)), DISCHARGE_RUNNING);
		run_ms(1000, 1);
		host_load_fail(HOST_FOREVER);
		if (ending == 0) {
			discharge_stop(hal_millis());
		} else if (ending == 1) {
			host_battery_set_mv(2500);
		} else {
			host_adc_fail(HAL_ADC_BATTERY, HAL_STATUS_ERROR, HOST_FOREVER);
		}
		run_ms(1000, 1);
		CHECK(host_load_emergency());
		check_ended(DISCHARGE_FAULT_LOAD);
	}
}

/* With the pin latched off no current flows, so nothing may be counted. */
TEST(no_test_runs_after_an_emergency_off)
{
	setup();
	CHECK_EQ(start(config_cc(500)), DISCHARGE_RUNNING);
	host_load_fail(1);
	discharge_stop(hal_millis());
	CHECK(host_load_emergency());
	(void)start(config_cc(500));
	if (host_load_emergency()) {
		CHECK(state() != DISCHARGE_RUNNING);
	}
}

/* ---- counter wrap -------------------------------------------------------- */

TEST(millis_wraps_during_a_test)
{
	/* hal_millis() overflows one hour after the start */
	uint64_t start_us = ((1ull << 32) - HOUR_MS) * 1000u;

	setup_at(start_us);
	CHECK_EQ(start(config_cc(1000)), DISCHARGE_RUNNING);
	run_ms(3 * HOUR_MS, 10);
	CHECK(hal_millis() < 3 * HOUR_MS);
	CHECK_EQ(state(), DISCHARGE_RUNNING);
	check_near("mAh", discharge_status()->mah, 3000, 1);
	check_near("ms", discharge_status()->elapsed_ms, 3.0 * HOUR_MS, 100);
	host_battery_set_mv(2000);
	run_ms(1000, 10);
	check_ended(DISCHARGE_DONE);
}

TEST(voltage_above_the_range_is_refused_and_ends_a_test)
{
	setup();
	host_battery_set_raw(HAL_ADC_FULL_SCALE);
	check_refused(config_cc(500), DISCHARGE_REFUSED_HIGH);
	host_battery_set_mv(3700);
	CHECK_EQ(start(config_cc(500)), DISCHARGE_RUNNING);
	host_battery_set_raw(HAL_ADC_FULL_SCALE);
	run_ms(1000, 10);
	CHECK_EQ(state(), DISCHARGE_FAULT_HIGH);
	CHECK_EQ(host_load_duty(), 0);
}

TEST(a_hot_battery_ends_a_test_but_a_missing_sensor_does_not)
{
	setup();
	host_temperature_set(NAN);
	CHECK_EQ(start(config_cc(500)), DISCHARGE_RUNNING);
	run_ms(10000, 10);
	CHECK_EQ(state(), DISCHARGE_RUNNING);
	host_temperature_set(65);
	run_ms(1000, 10);
	CHECK_EQ(state(), DISCHARGE_FAULT_HOT);
	CHECK_EQ(host_load_duty(), 0);
}
