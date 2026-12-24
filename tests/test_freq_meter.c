/*
 * test_freq_meter.c - auto-ranging frequency measurement
 *
 * Tolerances: counting for 0.5 s resolves 2 Hz; timing whole periods is limited
 * by the timer clock only. The simulated clock itself is exact.
 */
#include <math.h>
#include "app_config.h"
#include "freq_meter.h"
#include "host_app.h"
#include "test.h"

/* Long enough for a spoilt gate in either mode and a change of range. */
#define SETTLE_MS 8000u

static void setup(double hz)
{
	host_reset();
	CHECK_EQ(hal_init(), HAL_STATUS_OK);
	host_freq_set_hz(hz);
	freq_meter_start(hal_millis());
}

static void run_ms(uint32_t ms)
{
	for (uint32_t t = 0; t < ms; t++) {
		host_advance_ms(1);
		freq_meter_tick(hal_millis());
	}
}

static void check_hz(double hz)
{
	double tolerance = (hz < FREQ_PERIOD_BELOW_HZ) ? 0.001 + hz * 1e-5
			: 2.1 + hz * 1e-5;
	double measured = (double)freq_meter_millihertz() / 1000.0;

	if (freq_meter_state() != FREQ_METER_OK) {
		TEST_FAIL("%g Hz: state is %d, expected OK", hz,
				(int)freq_meter_state());
	} else if (fabs(measured - hz) > tolerance) {
		TEST_FAIL("%g Hz: measured %g, tolerance %g", hz, measured,
				tolerance);
	}
}

/* The reading must be right and stay right, gate after gate. */
static void check_steady(double hz)
{
	for (int i = 0; i < 40; i++) {
		check_hz(hz);
		run_ms(333);
	}
}

TEST(accuracy_from_1_hz_to_40_mhz)
{
	static const double hz[] = { 1, 1.5, 2, 3.3, 10, 50, 60, 123.456, 1000,
			3210.5, 4990, 5010, 7500, 9990, 10010, 25000, 100000, 164000,
			165000, 503292, 999000, 1001000, 8e6, 16e6, 39999999, 40e6 };

	host_reset();
	for (size_t i = 0; i < sizeof hz / sizeof hz[0]; i++) {
		host_freq_set_hz(hz[i]);
		freq_meter_start(hal_millis());
		run_ms(SETTLE_MS);
		check_steady(hz[i]);
		freq_meter_stop();
	}
}

TEST(accuracy_over_a_fine_sweep)
{
	host_reset();
	for (double hz = 1.07; hz < 40e6; hz *= 1.19) {
		host_freq_set_hz(hz);
		freq_meter_start(hal_millis());
		run_ms(SETTLE_MS);
		check_hz(hz);
		freq_meter_stop();
	}
}

TEST(waits_until_the_first_result)
{
	setup(1000);
	CHECK_EQ(freq_meter_state(), FREQ_METER_WAIT);
	run_ms(100);
	CHECK_EQ(freq_meter_state(), FREQ_METER_WAIT);
	run_ms(SETTLE_MS);
	check_hz(1000);
	freq_meter_stop();
	freq_meter_start(hal_millis());
	CHECK_EQ(freq_meter_state(), FREQ_METER_WAIT);
}

TEST(no_signal_is_reported_and_steady)
{
	setup(0);
	run_ms(SETTLE_MS);
	for (int i = 0; i < 100; i++) {
		CHECK_EQ(freq_meter_state(), FREQ_METER_NO_SIGNAL);
		run_ms(100);
	}
}

/* ---- the input changes while measuring ----------------------------------- */

static void check_change(double from, double to)
{
	host_freq_set_hz(from);
	freq_meter_start(hal_millis());
	run_ms(SETTLE_MS + 137);
	host_freq_set_hz(to);
	run_ms(SETTLE_MS);
	if (to > 0) {
		check_hz(to);
	} else {
		CHECK_EQ(freq_meter_state(), FREQ_METER_NO_SIGNAL);
	}
	freq_meter_stop();
}

TEST(range_changes_downwards)
{
	host_reset();
	check_change(40e6, 5);
	check_change(1e6, 100);
	check_change(503292, 4000);
	check_change(12000, 7000);
	check_change(7000, 4000);
}

TEST(range_changes_upwards_below_the_input_filter)
{
	host_reset();
	check_change(5, 1000);
	check_change(100, 9000);
	check_change(100, 12000);
	check_change(1000, 100000);
	check_change(1, 160000);
}

/* A port without an input filter sees the edges and reports the overrun. */
TEST(range_change_on_overrun)
{
	host_reset();
	host_freq_set_period_limits(0, HOST_FREQ_OVERRUN_HZ);
	check_change(0, 503292);
	check_change(100, 2e6);
	check_change(100, 40e6);
}

/* The PERIOD input sees nothing at all above its filter. */
TEST(range_change_into_the_filtered_band)
{
	host_reset();
	check_change(100, 200000);
	check_change(1000, 503292);
	check_change(1000, 900000);
	check_change(100, 40e6);
}

TEST(signal_disappears)
{
	host_reset();
	check_change(40e6, 0);
	check_change(503292, 0);
	check_change(7000, 0);
	check_change(1000, 0);
	check_change(1, 0);
}

TEST(slow_signal_appears)
{
	host_reset();
	check_change(0, 1);
	check_change(0, 1000);
	check_change(0, 7000);
	check_change(0, 100000);
}

TEST(fast_signal_appears)
{
	host_reset();
	check_change(0, 170000);
	check_change(0, 503292);
	check_change(0, 1e6);
	check_change(0, 2e6);
	check_change(0, 40e6);
}

/* ---- the rest ------------------------------------------------------------ */

TEST(late_passes_do_not_spoil_the_reading)
{
	setup(1234567);
	for (int i = 0; i < 40; i++) {
		host_advance_ms(777);
		freq_meter_tick(hal_millis());
	}
	check_hz(1234567);
}

TEST(counters_wrap_during_a_measurement)
{
	/* hal_micros() and then hal_millis() overflow while measuring */
	const uint64_t starts[] = { (1ull << 32) - 5000000u,
			((1ull << 32) - 5000u) * 1000u };
	const double hz[] = { 50, 503292 };

	for (int i = 0; i < 4; i++) {
		host_reset_at(starts[i / 2]);
		host_freq_set_hz(hz[i & 1]);
		freq_meter_start(hal_millis());
		run_ms(4000);
		check_steady(hz[i & 1]);
		freq_meter_stop();
	}
}

TEST(stop_releases_the_input)
{
	setup(1000);
	CHECK(host_freq_running());
	freq_meter_stop();
	CHECK(!host_freq_running());
	freq_meter_stop();
	CHECK(!host_freq_running());
}

TEST(unsupported_input)
{
	host_reset();
	host_set_unsupported(HOST_FEATURE_FREQ_COUNT, true);
	host_set_unsupported(HOST_FEATURE_FREQ_PERIOD, true);
	freq_meter_start(hal_millis());
	run_ms(SETTLE_MS);
	CHECK_EQ(freq_meter_state(), FREQ_METER_UNSUPPORTED);
}

TEST(a_port_that_can_only_count)
{
	host_reset();
	host_set_unsupported(HOST_FEATURE_FREQ_PERIOD, true);
	freq_meter_start(hal_millis());
	run_ms(3000);
	CHECK_EQ(freq_meter_state(), FREQ_METER_NO_SIGNAL);
	host_freq_set_hz(100000);
	run_ms(3000);
	CHECK_EQ(freq_meter_state(), FREQ_METER_OK);
	CHECK(llabs((long long)freq_meter_millihertz() - 100000000ll) < 20000ll);
	host_freq_set_hz(2000);
	run_ms(3000);
	CHECK_EQ(freq_meter_state(), FREQ_METER_OK);
	CHECK(llabs((long long)freq_meter_millihertz() - 2000000ll) < 20000ll);
}
