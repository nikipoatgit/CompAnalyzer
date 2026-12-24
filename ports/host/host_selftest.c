/*
 * host_selftest.c - are the models themselves right?
 */
#include <math.h>
#include "app_config.h"
#include "hal_host.h"
#include "lcd_emulator.h"
#include "test.h"

#define CHECK_NEAR(actual, expected, tolerance) \
	CHECK(fabs((double)(actual) - (double)(expected)) <= (double)(tolerance))

TEST(clock_only_moves_when_something_takes_time)
{
	uint16_t raw;
	uint8_t byte = 0;

	host_reset_at((1ull << 32) - 10u);
	CHECK_EQ(hal_micros(), UINT32_MAX - 9u);
	CHECK_EQ(hal_adc_read(HAL_ADC_BATTERY, &raw), HAL_STATUS_OK);
	CHECK_EQ(hal_micros(), 15);
	CHECK_EQ(hal_i2c_write(LCD_I2C_ADDR, &byte, 1), HAL_STATUS_OK);
	CHECK_EQ(hal_micros(), 15 + 180);
	host_reset_at(((1ull << 32) - 1u) * 1000u);
	CHECK_EQ(hal_millis(), UINT32_MAX);
	hal_delay_ms(2);
	CHECK_EQ(hal_millis(), 1);
}

TEST(battery_follows_the_load)
{
	host_battery_t battery = { 3200, 3000, 100, 100, 1000, 500 };
	uint16_t raw;

	host_reset();
	(void)hal_init();
	host_battery_set_raw(1234);
	CHECK_EQ(hal_adc_read(HAL_ADC_BATTERY, &raw), HAL_STATUS_OK);
	CHECK_EQ(raw, 1234);

	host_battery_set_model(&battery);
	CHECK_EQ(hal_load_set_duty(550), HAL_STATUS_OK);
	CHECK_NEAR(host_load_current_ma(), 500, 1e-9);
	CHECK_NEAR(host_battery_mv(), 3150, 1e-9);
	host_advance_ms(360000); /* 0.1 h at 500 mA */
	CHECK_NEAR(host_battery_drawn_mah(), 50, 1e-6);
	CHECK_NEAR(host_battery_mv(), 3050, 1e-6);

	host_load_fail(1);
	CHECK_EQ(hal_load_set_duty(0), HAL_STATUS_ERROR);
	CHECK_EQ(host_load_duty(), 550);
	hal_emergency_off();
	CHECK_NEAR(host_load_current_ma(), 0, 0);
}

TEST(capacitor_charges_exponentially)
{
	host_reset();
	host_cap_set_pf(900000);
	host_cap_set_stray_pf(100000); /* 1 uF * 1 kOhm = 1 ms */
	(void)hal_cap_drive(HAL_CAP_CHARGE_LOW);
	host_advance_us(400);
	host_advance_us(600);
	CHECK_NEAR(host_cap_voltage(), 1.0 - exp(-1.0), 1e-9);
	(void)hal_cap_drive(HAL_CAP_OFF);
	host_advance_ms(1000);
	CHECK_NEAR(host_cap_voltage(), 1.0 - exp(-1.0), 1e-9);
	(void)hal_cap_drive(HAL_CAP_DISCHARGE);
	host_advance_ms(1);
	CHECK_NEAR(host_cap_voltage(), (1.0 - exp(-1.0)) * exp(-1.0), 1e-9);

	host_cap_set_leak_ohm(1000000);
	(void)hal_cap_drive(HAL_CAP_CHARGE_HIGH);
	host_advance_ms(60000);
	CHECK_NEAR(host_cap_voltage(), 0.5, 1e-6);
	host_cap_set_short(true);
	host_advance_ms(1);
	CHECK_NEAR(host_cap_voltage(), 0, 1e-6);
}

TEST(frequency_counting)
{
	hal_freq_sample_t sample;

	host_reset();
	host_freq_set_hz(1e6);
	(void)hal_freq_start(HAL_FREQ_COUNT);
	host_advance_ms(500);
	CHECK_EQ(hal_freq_stop(&sample), HAL_STATUS_OK);
	CHECK_EQ(sample.periods, 500000);
	CHECK_EQ(sample.ticks, 500000);
	CHECK_EQ(sample.tick_hz, 1000000);
	CHECK_EQ(hal_freq_stop(&sample), HAL_STATUS_ERROR);
}

TEST(frequency_period)
{
	hal_freq_sample_t sample;

	host_reset();
	host_freq_set_hz(50);
	(void)hal_freq_start(HAL_FREQ_PERIOD);
	for (int i = 0; i < 2000; i++) {
		host_advance_ms(1);
	}
	(void)hal_freq_stop(&sample);
	CHECK_EQ(sample.periods, 99);
	CHECK_NEAR(sample.ticks, 99 * 0.02 * HOST_FREQ_TIMER_HZ, 2);

	host_freq_set_hz(100000); /* reaches the edge limit after 0.3 s */
	(void)hal_freq_start(HAL_FREQ_PERIOD);
	for (int i = 0; i < 2000; i++) {
		host_advance_ms(1);
	}
	(void)hal_freq_stop(&sample);
	CHECK_EQ(sample.periods, HOST_FREQ_MAX_EDGES - 1);
	CHECK_NEAR(sample.ticks, 29999.0 * 840.0, 2);
	CHECK(!sample.overrun);

	host_freq_set_hz(2e6); /* removed by the input filter */
	(void)hal_freq_start(HAL_FREQ_PERIOD);
	host_advance_ms(10);
	(void)hal_freq_stop(&sample);
	CHECK_EQ(sample.periods, 0);
	CHECK(!sample.overrun);

	host_freq_set_period_limits(0, 1e6);
	(void)hal_freq_start(HAL_FREQ_PERIOD);
	host_advance_ms(10);
	(void)hal_freq_stop(&sample);
	CHECK(sample.overrun);
}

TEST(watchdog_tracks_the_longest_gap)
{
	host_reset();
	host_advance_ms(5000);
	CHECK_EQ(host_watchdog_longest_us(), 0);
	(void)hal_init();
	host_advance_ms(30);
	hal_watchdog_kick();
	host_advance_ms(10);
	hal_watchdog_kick();
	CHECK_EQ(host_watchdog_longest_us(), 30000);
	host_advance_ms(40);
	CHECK_EQ(host_watchdog_longest_us(), 40000);
}

/* ---- LCD: hand-made bus traffic, independent of the driver --------------- */

static uint64_t s_t;

static void put(uint8_t value)
{
	s_t += 90;
	lcd_emu_write(value, s_t);
}

static void nibble(uint8_t high, uint8_t rs)
{
	put((uint8_t)(high | rs | 0x08));
	put((uint8_t)(high | rs | 0x0C));
	put((uint8_t)(high | rs | 0x08));
}

static void byte(uint8_t value, uint8_t rs)
{
	nibble(value & 0xF0, rs);
	nibble((uint8_t)(value << 4), rs);
}

static void lcd_bring_up(void)
{
	lcd_emu_power_up(0);
	s_t = 45000;
	put(0x08);
	nibble(0x30, 0);
	s_t += 4200;
	nibble(0x30, 0);
	s_t += 100;
	nibble(0x30, 0);
	nibble(0x20, 0);
	byte(0x28, 0);
	byte(0x0C, 0);
	byte(0x01, 0);
	s_t += 1520;
	byte(0x06, 0);
}

TEST(lcd_decodes_text)
{
	lcd_bring_up();
	CHECK_STR(lcd_emu_first_violation(), "");
	CHECK(lcd_emu_4bit_mode());
	CHECK(lcd_emu_display_on());
	byte('H', 1);
	byte('i', 1);
	byte(0x80 | 0x4F, 0);
	byte('!', 1);
	CHECK_STR(lcd_emu_row(0), "Hi              ");
	CHECK_STR(lcd_emu_row(1), "               !");
	CHECK_EQ(lcd_emu_violations(), 0);
}

TEST(lcd_flags_violations)
{
	lcd_bring_up();
	put(0x08);
	put(0x4C); /* data together with the rising edge */
	CHECK_EQ(lcd_emu_violations(), 1);

	lcd_bring_up();
	put(0x48);
	put(0x4C);
	put(0x08); /* data together with the falling edge */
	CHECK_EQ(lcd_emu_violations(), 1);

	lcd_bring_up();
	byte(0x01, 0);
	byte('x', 1); /* too soon after clear */
	CHECK(lcd_emu_violations() > 0);

	lcd_emu_power_up(0);
	s_t = 45000;
	put(0x08);
	nibble(0x30, 0);
	nibble(0x30, 0); /* too soon after the first 0x3 */
	CHECK_EQ(lcd_emu_violations(), 1);

	lcd_emu_power_up(0);
	s_t = 1000;
	put(0x08);
	nibble(0x30, 0); /* too soon after power-up */
	CHECK_EQ(lcd_emu_violations(), 1);
}
