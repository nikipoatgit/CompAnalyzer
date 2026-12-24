/*
 * test_cap_meter.c - capacitance from the charging curve
 *
 * The simulated part follows the RC equations exactly, so 0.5 % leaves room for
 * ADC and clock resolution only. One conversion takes 25 us: less than 7 pF is
 * charged through 1 Mohm by then and may read as nothing.
 */
#include <math.h>
#include "app_config.h"
#include "cap_meter.h"
#include "host_app.h"
#include "test.h"

#define NF 1e3 /* in pF */
#define UF 1e6
#define TOLERANCE 0.005
#define SMALLEST_PF 7.0
/* Two complete measurements of 3000 uF. */
#define SETTLE_MS 45000u

static uint64_t s_longest_tick_us;

static void setup(void)
{
	host_reset();
	CHECK_EQ(hal_init(), HAL_STATUS_OK);
	s_longest_tick_us = 0;
}

static void pass(void)
{
	uint64_t begin = host_now_us();

	cap_meter_tick(hal_millis());
	if (host_now_us() - begin > s_longest_tick_us) {
		s_longest_tick_us = host_now_us() - begin;
	}
	host_advance_ms(1);
}

static void run_ms(uint32_t ms)
{
	uint64_t end = host_now_us() + ms * 1000ull;

	while (host_now_us() < end) {
		pass();
	}
}

/* Start afresh and wait for the first result. */
static cap_meter_state_t measure(void)
{
	uint64_t end = host_now_us() + 120000000u;

	cap_meter_start(hal_millis());
	while (cap_meter_state() == CAP_METER_WAIT && host_now_us() < end) {
		pass();
	}
	return cap_meter_state();
}

static void check_pf(double pf)
{
	double measured = (double)cap_meter_picofarads();
	double tolerance = fmax(pf * TOLERANCE, pf < 10.0 ? SMALLEST_PF : 0.0);

	if (cap_meter_state() != CAP_METER_OK) {
		TEST_FAIL("%g pF: state is %d, expected OK", pf,
				(int)cap_meter_state());
	} else if (fabs(measured - pf) > tolerance) {
		TEST_FAIL("%g pF: measured %g", pf, measured);
	}
}

/* ---- accuracy ------------------------------------------------------------ */

TEST(accuracy_from_0_to_3000_uf)
{
	setup();
	for (double pf = 10; pf < 3000 * UF; pf *= 1.37) {
		host_cap_set_pf(pf);
		(void)measure();
		check_pf(pf);
	}
	host_cap_set_pf(3000 * UF);
	(void)measure();
	check_pf(3000 * UF);
	for (double pf = 0; pf < 10; pf += 1) {
		host_cap_set_pf(pf);
		(void)measure();
		check_pf(pf);
	}
}

TEST(reading_stays_steady)
{
	const double parts[] = { 0, 22, 100 * NF, 290 * NF, 500 * NF, 720 * NF,
			10 * UF };

	setup();
	for (size_t i = 0; i < sizeof parts / sizeof parts[0]; i++) {
		host_cap_set_pf(parts[i]);
		(void)measure();
		for (int n = 0; n < 100; n++) {
			check_pf(parts[i]);
			run_ms(100);
		}
	}
}

TEST(a_tick_never_blocks_longer_than_promised)
{
	const double parts[] = { 0, 100, 10 * NF, 300 * NF, 100 * UF };

	setup();
	for (size_t i = 0; i < sizeof parts / sizeof parts[0]; i++) {
		host_cap_set_pf(parts[i]);
		cap_meter_start(hal_millis());
		run_ms(5000);
	}
	/* one conversion may be in progress when the time is up */
	CHECK(s_longest_tick_us <= CAP_BURST_US + 2 * HOST_ADC_US);
}

/* ---- parts change while measuring ---------------------------------------- */

TEST(parts_are_swapped_in_any_order)
{
	const double parts[] = { 0, 100, 1000 * UF, 100 * NF, 0, 3000 * UF, 47,
			10 * UF, 400 * NF, 10 * UF, 0 };

	setup();
	cap_meter_start(hal_millis());
	for (size_t i = 0; i < sizeof parts / sizeof parts[0]; i++) {
		host_cap_set_pf(parts[i]);
		run_ms(SETTLE_MS);
		check_pf(parts[i]);
	}
}

TEST(precharged_parts_are_emptied_first)
{
	const double parts[] = { 100, 100 * NF, 100 * UF, 3000 * UF };

	setup();
	for (size_t i = 0; i < 4; i++) {
		host_cap_set_pf(parts[i]);
		host_cap_set_voltage(1.0);
		CHECK_EQ(measure(), CAP_METER_OK);
		check_pf(parts[i]);
	}
}

/* ---- no usable part ------------------------------------------------------ */

TEST(short_circuit_is_over_range)
{
	setup();
	host_cap_set_short(true);
	CHECK_EQ(measure(), CAP_METER_OVER_RANGE);
	host_cap_set_short(false);
	host_cap_set_pf(100 * NF);
	run_ms(SETTLE_MS);
	check_pf(100 * NF);
	host_cap_set_short(true); /* now from the high range */
	run_ms(SETTLE_MS);
	CHECK_EQ(cap_meter_state(), CAP_METER_OVER_RANGE);
}

/* cap_meter.h: OVER_RANGE is "too large, shorted or leaky". */
static void check_leaky(double pf, double ohm)
{
	cap_meter_state_t state;

	setup();
	host_cap_set_pf(pf);
	host_cap_set_leak_ohm(ohm);
	state = measure();
	if (state != CAP_METER_OVER_RANGE) {
		TEST_FAIL("%g pF with %g ohm: state is %d, expected OVER_RANGE", pf,
				ohm, (int)state);
	}
}

TEST(resistor_is_over_range)
{
	check_leaky(0, 100e3);
	check_leaky(0, 10e3);
	check_leaky(0, 500);
}

TEST(leaky_capacitor_is_over_range)
{
	check_leaky(100 * NF, 900e3);
	check_leaky(100 * NF, 1.5e3);
	check_leaky(100 * UF, 500);
}

TEST(large_capacitor_tolerates_a_small_leak)
{
	setup();
	host_cap_set_pf(100 * UF);
	host_cap_set_leak_ohm(900e3);
	CHECK_EQ(measure(), CAP_METER_OK);
	check_pf(100 * UF);
}

/* An empty but huge part is either measured or too large, never "charged". */
TEST(huge_capacitor_is_not_called_charged)
{
	uint64_t end;

	setup();
	host_cap_set_pf(10000 * UF);
	cap_meter_start(hal_millis());
	end = host_now_us() + 200000000u;
	while (host_now_us() < end && cap_meter_state() != CAP_METER_NOT_EMPTY) {
		pass();
	}
	CHECK(cap_meter_state() != CAP_METER_NOT_EMPTY);
}

TEST(voltage_that_cannot_be_removed)
{
	setup();
	host_cap_hold_raw(2000);
	CHECK_EQ(measure(), CAP_METER_NOT_EMPTY);
	host_cap_hold_raw(-1);
	host_cap_set_pf(1 * UF);
	run_ms(SETTLE_MS);
	check_pf(1 * UF);
}

/* ---- stray capacitance --------------------------------------------------- */

TEST(zero_removes_the_stray_capacitance)
{
	setup();
	host_cap_set_stray_pf(45);
	CHECK_EQ(measure(), CAP_METER_OK);
	check_pf(45);
	cap_meter_zero();
	CHECK((double)cap_meter_picofarads() < 1.0);
	host_cap_set_pf(100);
	run_ms(2000);
	check_pf(100);
	/* zeroing replaces the old offset, it does not add up */
	host_cap_set_pf(0);
	run_ms(2000);
	cap_meter_zero();
	host_cap_set_pf(330);
	run_ms(2000);
	check_pf(330);
	/* less than the offset is nothing, not a negative value */
	host_cap_set_stray_pf(20);
	host_cap_set_pf(0);
	run_ms(2000);
	CHECK((double)cap_meter_picofarads() == 0.0);
}

TEST(zero_ignores_a_real_part)
{
	setup();
	host_cap_set_pf(2 * NF); /* above CAP_ZERO_MAX_PF */
	CHECK_EQ(measure(), CAP_METER_OK);
	cap_meter_zero();
	check_pf(2 * NF);
}

TEST(zero_needs_a_valid_reading)
{
	setup();
	host_cap_set_pf(100);
	CHECK_EQ(measure(), CAP_METER_OK);
	host_adc_fail(HAL_ADC_CAP, HAL_STATUS_ERROR, HOST_FOREVER);
	run_ms(1000);
	CHECK_EQ(cap_meter_state(), CAP_METER_ADC_ERROR);
	cap_meter_zero();
	host_adc_fail(HAL_ADC_CAP, HAL_STATUS_ERROR, 0);
	run_ms(1000);
	check_pf(100);
}

/* ---- failures ------------------------------------------------------------ */

TEST(adc_failure_is_reported_and_recovers)
{
	const double parts[] = { 0, 10 * NF, 100 * UF };

	for (int i = 0; i < 3; i++) {
		setup();
		host_cap_set_pf(parts[i]);
		cap_meter_start(hal_millis());
		run_ms(50 * (i + 1));
		host_adc_fail(HAL_ADC_CAP, i == 1 ? HAL_STATUS_TIMEOUT
				: HAL_STATUS_ERROR, HOST_FOREVER);
		run_ms(1000);
		CHECK_EQ(cap_meter_state(), CAP_METER_ADC_ERROR);
		CHECK_EQ(host_cap_drive_state(), HAL_CAP_DISCHARGE);
		host_adc_fail(HAL_ADC_CAP, HAL_STATUS_ERROR, 0);
		run_ms(5000);
		check_pf(parts[i]);
	}
}

/* hal.h: a missing feature makes the instrument "NOT AVAILABLE". */
TEST(missing_drive_is_unsupported)
{
	setup();
	host_set_unsupported(HOST_FEATURE_CAP_DRIVE, true);
	CHECK_EQ(measure(), CAP_METER_UNSUPPORTED);
}

TEST(missing_adc_channel_is_unsupported)
{
	setup();
	host_set_unsupported(HOST_FEATURE_ADC_CAP, true);
	CHECK_EQ(measure(), CAP_METER_UNSUPPORTED);
}

TEST(stop_releases_the_pins)
{
	const uint32_t after_ms[] = { 0, 1, 50, 5000 };

	for (int i = 0; i < 4; i++) {
		setup();
		host_cap_set_pf(100 * UF);
		cap_meter_start(hal_millis());
		run_ms(after_ms[i]);
		cap_meter_stop();
		CHECK_EQ(host_cap_drive_state(), HAL_CAP_OFF);
		run_ms(500);
		CHECK_EQ(host_cap_drive_state(), HAL_CAP_OFF);
	}
}

/* ---- counter wrap -------------------------------------------------------- */

TEST(counters_wrap_during_a_measurement)
{
	const double parts[] = { 100, 100 * NF, 100 * UF };

	for (int i = 0; i < 3; i++) {
		/* hal_micros() overflows 1 s after the start, hal_millis() too in
		 * the second round */
		for (int millis = 0; millis < 2; millis++) {
			host_reset_at((millis ? (1ull << 32) * 1000u : 1ull << 32)
					- 1000000u);
			host_cap_set_pf(parts[i]);
			cap_meter_start(hal_millis());
			run_ms(2000); /* 100 uF takes 1.5 s with its ESR */
			for (int n = 0; n < 200; n++) {
				check_pf(parts[i]);
				run_ms(10);
			}
		}
	}
}
