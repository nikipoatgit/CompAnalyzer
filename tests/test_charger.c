/*
 * test_charger.c - lithium charger logic against the battery model
 */
#include <math.h>
#include "app_config.h"
#include "charger.h"
#include "discharge.h"
#include "hal_host.h"
#include "test.h"

static const charger_config_t config = { .target_cv = 420, .i_set_ma = 500,
		.max_hours = 5 };

/* A cell whose voltage rises from empty_mv to full_mv over its capacity. */
static void connect_cell(double start_mv)
{
	host_battery_t cell = host_battery_default();

	host_reset();
	CHECK_EQ(hal_init(), HAL_STATUS_OK);
	cell.full_mv = start_mv; /* "drawn" becomes negative while charging */
	cell.empty_mv = start_mv - 1200.0;
	cell.capacity_mah = 1000.0;
	cell.resistance_mohm = 100.0;
	host_battery_set_model(&cell);
}

static double highest_mv;

static void run_ms(uint32_t ms)
{
	uint64_t end = host_now_us() + ms * 1000ull;

	while (host_now_us() < end) {
		charger_tick(hal_millis());
		highest_mv = fmax(highest_mv, host_battery_mv());
		host_advance_ms(20);
	}
}

static void check_off(charger_state_t state)
{
	CHECK_EQ(charger_status()->state, state);
	CHECK_EQ(host_charger_duty(), 0);
	CHECK_EQ(charger_status()->i_ma, 0);
	CHECK(!host_was_shoot_through());
}

TEST(full_charge_is_cc_then_cv)
{
	connect_cell(3500);
	CHECK_EQ(charger_start(&config, hal_millis()), CHARGER_CC);
	CHECK_EQ(host_charger_duty(), 0);
	run_ms(60000);
	CHECK_EQ(charger_status()->state, CHARGER_CC);
	CHECK(fabs(host_charger_current_ma() - 500.0) < 1.0);
	run_ms(3900000u);
	CHECK_EQ(charger_status()->state, CHARGER_CV);
	run_ms(3u * 3600000u);
	check_off(CHARGER_DONE);
	CHECK(highest_mv < 4215.0);
	CHECK(host_battery_mv() > 4180.0);
	CHECK(fabs((double)charger_status()->mah + host_battery_drawn_mah()) < 5.0);
}

TEST(deeply_discharged_cell_gets_a_tenth)
{
	connect_cell(2500);
	CHECK_EQ(charger_start(&config, hal_millis()), CHARGER_PRECHARGE);
	run_ms(60000);
	CHECK(fabs(host_charger_current_ma() - 50.0) < 1.0);
	run_ms(CHG_PRECHARGE_MAX_MS);
	check_off(CHARGER_FAULT_TIMEOUT); /* 1.2 V/Ah: 25 mAh is not enough */
}

TEST(refuses_bad_cells_and_settings)
{
	charger_config_t bad = config;

	connect_cell(1500);
	CHECK_EQ(charger_start(&config, 0), CHARGER_REFUSED_BATTERY);
	connect_cell(4200);
	CHECK_EQ(charger_start(&config, 0), CHARGER_REFUSED_FULL);
	connect_cell(3500);
	bad.target_cv = 500;
	CHECK_EQ(charger_start(&bad, 0), CHARGER_REFUSED_CONFIG);
	host_battery_set_connected(false);
	CHECK_EQ(charger_start(&config, 0), CHARGER_REFUSED_BATTERY);
	check_off(CHARGER_REFUSED_BATTERY);
	CHECK_EQ(host_charger_max_duty(), 0);
}

TEST(removed_cell_stops_within_200_ms)
{
	connect_cell(3500);
	(void)charger_start(&config, hal_millis());
	run_ms(10000);
	host_battery_set_connected(false);
	run_ms(200);
	check_off(CHARGER_FAULT_VOLTAGE);
}

TEST(temperature_limits)
{
	static const double bad[] = { -5.0, 50.0, NAN };

	for (int i = 0; i < 3; i++) {
		connect_cell(3500);
		(void)charger_start(&config, hal_millis());
		run_ms(5000);
		CHECK(charger_is_active());
		CHECK(abs(charger_status()->deci_c - 250) <= 5);
		host_temperature_set(bad[i]);
		run_ms(500);
		check_off(CHARGER_FAULT_TEMPERATURE);
		CHECK_EQ(charger_start(&config, hal_millis()),
				CHARGER_FAULT_TEMPERATURE);
	}
}

TEST(adc_failure_and_user_stop)
{
	connect_cell(3500);
	(void)charger_start(&config, hal_millis());
	run_ms(5000);
	host_adc_fail(HAL_ADC_BATTERY, HAL_STATUS_TIMEOUT, HOST_FOREVER);
	run_ms(600);
	check_off(CHARGER_FAULT_ADC);

	connect_cell(3500);
	(void)charger_start(&config, hal_millis());
	run_ms(5000);
	charger_stop(hal_millis());
	check_off(CHARGER_STOPPED);
}

TEST(stuck_output_ends_in_emergency_off)
{
	connect_cell(3500);
	(void)charger_start(&config, hal_millis());
	run_ms(5000);
	host_charger_fail(HOST_FOREVER);
	run_ms(300);
	CHECK_EQ(charger_status()->state, CHARGER_FAULT_HARDWARE);
	CHECK(host_load_emergency());
	CHECK(host_charger_current_ma() == 0.0);
}

TEST(safety_timer_and_clock_wrap)
{
	charger_config_t slow = config;

	connect_cell(3500);
	slow.i_set_ma = 50;
	slow.max_hours = 1;
	(void)charger_start(&slow, hal_millis());
	run_ms(3599000);
	CHECK(charger_is_active());
	run_ms(2000);
	check_off(CHARGER_FAULT_TIMEOUT);
	CHECK(charger_status()->mah == 49 || charger_status()->mah == 50);
}

TEST(voltage_reading_follows_the_real_reference)
{
	connect_cell(3700);
	host_vref_set(2900, HAL_STATUS_OK);
	(void)charger_start(&config, hal_millis());
	CHECK(abs((int)charger_status()->v_mv - 3700) <= 5);
	charger_stop(hal_millis());
	host_vref_set(2900, HAL_STATUS_ERROR);
	CHECK_EQ(charger_start(&config, hal_millis()), CHARGER_FAULT_ADC);
}

TEST(guessed_reference_refuses_to_charge)
{
	connect_cell(3700);
	host_vref_set(3300, HAL_STATUS_UNSUPPORTED);
	CHECK_EQ(charger_start(&config, hal_millis()), CHARGER_UNSUPPORTED);
	check_off(CHARGER_UNSUPPORTED);
	CHECK_EQ(host_charger_max_duty(), 0);
}

TEST(nearly_full_cell_ends_as_full)
{
	static const double start_mv[] = { 4195, 4196, 4198, 4199 };

	for (int i = 0; i < 4; i++) {
		connect_cell(start_mv[i]);
		(void)charger_start(&config, hal_millis());
		run_ms(2u * 3600000u);
		check_off(CHARGER_DONE);
	}
}

TEST(one_disturbed_sample_does_not_end_precharge)
{
	connect_cell(2300);
	CHECK_EQ(charger_start(&config, hal_millis()), CHARGER_PRECHARGE);
	run_ms(10000);
	host_battery_set_mv(3200);
	run_ms(BAT_SAMPLE_PERIOD_MS);
	host_battery_set_mv(2310);
	run_ms(30000);
	CHECK_EQ(charger_status()->state, CHARGER_PRECHARGE);
	CHECK(host_charger_current_ma() < 51.0);
	host_battery_set_mv(3200);
	run_ms(1000);
	CHECK_EQ(charger_status()->state, CHARGER_CC);
}

TEST(other_output_stuck_at_start_ends_in_emergency_off)
{
	static const discharge_config_t test = { .cutoff_cv = 300,
			.mode = DISCHARGE_CC, .i_set_ma = 500, .p_set_mw = 1000,
			.k = BAT_DEFAULT_K, .c = BAT_DEFAULT_C };

	connect_cell(3700);
	host_load_fail(1);
	CHECK_EQ(charger_start(&config, hal_millis()), CHARGER_FAULT_HARDWARE);
	CHECK(host_load_emergency());

	connect_cell(3700);
	host_charger_fail(1);
	CHECK_EQ(discharge_start(&test, hal_millis()), DISCHARGE_FAULT_LOAD);
	CHECK(host_load_emergency());
}
