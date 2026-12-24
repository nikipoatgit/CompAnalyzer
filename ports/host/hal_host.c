/*
 * hal_host.c - hal.h on a PC, with models of the parts around the MCU
 */
#include "hal_host.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app_config.h"
#include "lcd_emulator.h"

/* Reading the clock this often without time passing is an endless loop. */
#define CLOCK_READS_MAX 50000000u
#define SHORT_OHM 0.1

static struct {
	uint64_t now_us;
	uint32_t clock_reads;
	hal_status_t init_status;
	bool unsupported[HOST_FEATURE_COUNT];
	bool button[HAL_BUTTON_COUNT];

	bool battery_is_model;
	double battery_mv; /* fixed voltage */
	host_battery_t battery;
	double drawn_mah;

	uint16_t duty;
	uint16_t max_duty;
	bool emergency;
	uint32_t load_failures;

	uint16_t chg_duty;
	uint16_t chg_max_duty;
	uint32_t chg_failures;
	bool shoot_through;
	bool battery_open;
	double celsius;
	double vref_mv;
	hal_status_t vref_status;

	hal_status_t adc_status[HAL_ADC_COUNT];
	uint32_t adc_failures[HAL_ADC_COUNT];

	bool lcd_present;
	uint8_t lcd_addr;
	hal_status_t i2c_status;
	uint32_t i2c_failures;
	uint32_t i2c_break_after; /* HOST_FOREVER = no break */

	double cap_pf, cap_stray_pf, cap_leak_ohm;
	bool cap_short;
	double cap_esr_ohm;
	int cap_hold_raw;
	double cap_v; /* 0..1 of the supply */
	hal_cap_drive_t cap_drive;

	double freq_hz;
	double freq_phase; /* 0..1, a rising edge happens at 1 */
	double freq_filter_hz, freq_overrun_hz;
	bool freq_running;
	hal_freq_mode_t freq_mode;
	uint64_t freq_start_us;
	uint32_t freq_edges;
	double freq_first_us, freq_last_us; /* since freq_start_us */
	bool freq_overrun;

	bool wd_started;
	uint64_t wd_kick_us;
	uint64_t wd_longest_us;
} s;

static bool use_up(uint32_t *count)
{
	if (*count == 0) {
		return false;
	}
	if (*count != HOST_FOREVER) {
		(*count)--;
	}
	return true;
}

/* ---- models: what happens during dt -------------------------------------- */

double host_load_current_ma(void)
{
	double ma;

	if (!s.battery_is_model || s.emergency || s.duty == 0) {
		return 0.0;
	}
	ma = (s.duty - s.battery.c) * 10000.0 / s.battery.k;
	return fmax(ma, 0.0);
}

double host_charger_current_ma(void)
{
	if (s.emergency || s.chg_duty == 0) {
		return 0.0;
	}
	return fmax(((double)s.chg_duty - CHG_C) * 10000.0 / CHG_K, 0.0);
}

static void advance_cap(double dt_us)
{
	double leak = s.cap_short ? SHORT_OHM : s.cap_leak_ohm;
	double pf = s.cap_pf + s.cap_stray_pf;
	double conductance = (leak > 0.0) ? 1.0 / leak : 0.0;
	double current = 0.0; /* towards the supply, per unit of supply voltage */

	switch (s.cap_drive) {
	case HAL_CAP_DISCHARGE:
		conductance += 1.0 / (double)CAP_R_LOW_OHM;
		break;
	case HAL_CAP_CHARGE_LOW:
		current = 1.0 / (double)CAP_R_LOW_OHM;
		conductance += current;
		break;
	case HAL_CAP_CHARGE_HIGH:
		current = 1.0 / (double)CAP_R_HIGH_OHM;
		conductance += current;
		break;
	case HAL_CAP_PULSE:
		current = 1.0 / ((double)CAP_R_PULSE_OHM + s.cap_esr_ohm);
		conductance += current;
		break;
	case HAL_CAP_OFF:
	default:
		break;
	}
	if (conductance <= 0.0) {
		return; /* floating: keeps its charge */
	}

	double target = current / conductance;

	if (pf <= 0.0) {
		s.cap_v = target;
	} else {
		double tau_us = pf * 1e-6 / conductance; /* pF * ohm = 1e-6 us */

		s.cap_v = target + (s.cap_v - target) * exp(-dt_us / tau_us);
	}
}

static void advance_freq(uint64_t from_us, double dt_us)
{
	double phase = s.freq_phase + s.freq_hz * dt_us / 1e6;
	double edges = floor(phase);
	double old_phase = s.freq_phase;

	s.freq_phase = phase - edges;
	if (!s.freq_running || edges < 1.0) {
		return;
	}
	if (s.freq_mode == HAL_FREQ_COUNT) {
		s.freq_edges += (uint32_t)edges;
		return;
	}
	if (s.freq_overrun || (s.freq_filter_hz > 0.0
			&& s.freq_hz > s.freq_filter_hz)) {
		return;
	}
	if (s.freq_overrun_hz > 0.0 && s.freq_hz > s.freq_overrun_hz) {
		s.freq_overrun = true;
		return;
	}

	uint32_t room = HOST_FREQ_MAX_EDGES - s.freq_edges;
	uint32_t count = (edges < (double)room) ? (uint32_t)edges : room;
	double begin = (double)(from_us - s.freq_start_us);

	if (count == 0) {
		return;
	}
	if (s.freq_edges == 0) {
		s.freq_first_us = begin + (1.0 - old_phase) * 1e6 / s.freq_hz;
	}
	s.freq_last_us = begin + (count - old_phase) * 1e6 / s.freq_hz;
	s.freq_edges += count;
}

void host_advance_us(uint64_t us)
{
	if (us == 0) {
		return;
	}
	s.drawn_mah += (host_load_current_ma() - (s.battery_open ? 0.0
			: host_charger_current_ma())) * (double)us / 3.6e9;
	advance_cap((double)us);
	advance_freq(s.now_us, (double)us);
	s.now_us += us;
	s.clock_reads = 0;
}

void host_advance_ms(uint32_t ms)
{
	host_advance_us((uint64_t)ms * 1000u);
}

/* ---- reset and time ------------------------------------------------------ */

void host_reset_at(uint64_t start_us)
{
	memset(&s, 0, sizeof s);
	s.now_us = start_us;
	s.battery_mv = 3200.0;
	s.celsius = 25.0;
	s.vref_mv = 3000.0;
	s.lcd_present = true;
	s.lcd_addr = LCD_I2C_ADDR;
	s.i2c_break_after = HOST_FOREVER;
	s.cap_hold_raw = -1;
	s.freq_phase = 0.5;
	host_freq_set_period_limits(HOST_FREQ_FILTER_HZ, HOST_FREQ_OVERRUN_HZ);
	lcd_emu_power_up(start_us);
}

void host_reset(void)
{
	host_reset_at(0);
}

uint64_t host_now_us(void)
{
	return s.now_us;
}

static void count_clock_read(void)
{
	if (++s.clock_reads > CLOCK_READS_MAX) {
		fprintf(stderr, "hal_host: endless loop, the code waits for time to "
				"pass without calling anything that takes time\n");
		abort();
	}
}

hal_status_t hal_init(void)
{
	s.duty = 0;
	s.chg_duty = 0;
	s.emergency = false;
	s.freq_running = false;
	s.cap_drive = HAL_CAP_OFF;
	if (s.init_status != HAL_STATUS_OK) {
		s.emergency = true;
		return s.init_status;
	}
	s.wd_started = true;
	host_watchdog_restart_tracking();
	return HAL_STATUS_OK;
}

void host_init_fail(hal_status_t status)
{
	s.init_status = status;
}

uint32_t hal_millis(void)
{
	count_clock_read();
	return (uint32_t)(s.now_us / 1000u);
}

uint32_t hal_micros(void)
{
	count_clock_read();
	return (uint32_t)s.now_us;
}

void hal_delay_ms(uint32_t ms)
{
	host_advance_ms(ms);
}

void host_set_unsupported(host_feature_t feature, bool unsupported)
{
	s.unsupported[feature] = unsupported;
}

/* ---- watchdog ------------------------------------------------------------ */

void hal_watchdog_kick(void)
{
	s.wd_longest_us = host_watchdog_longest_us();
	s.wd_kick_us = s.now_us;
}

bool host_watchdog_started(void)
{
	return s.wd_started;
}

uint64_t host_watchdog_longest_us(void)
{
	uint64_t open = s.wd_started ? s.now_us - s.wd_kick_us : 0;

	return (open > s.wd_longest_us) ? open : s.wd_longest_us;
}

void host_watchdog_restart_tracking(void)
{
	s.wd_longest_us = 0;
	s.wd_kick_us = s.now_us;
}

/* ---- buttons ------------------------------------------------------------- */

bool hal_button_is_pressed(hal_button_t button)
{
	return (unsigned)button < HAL_BUTTON_COUNT && s.button[button];
}

void host_button_set(hal_button_t button, bool pressed)
{
	s.button[button] = pressed;
}

/* ---- battery and load ---------------------------------------------------- */

void host_battery_set_mv(double mv)
{
	s.battery_is_model = false;
	s.battery_mv = mv;
	s.drawn_mah = 0.0;
}

void host_battery_set_raw(uint16_t raw)
{
	host_battery_set_mv((double)raw * s.vref_mv * BAT_DIVIDER_NUM
			/ BAT_DIVIDER_DEN / HAL_ADC_FULL_SCALE);
}

host_battery_t host_battery_default(void)
{
	return (host_battery_t){ .full_mv = 3250.0, .empty_mv = 2950.0,
			.capacity_mah = 1000.0, .resistance_mohm = 50.0,
			.k = BAT_DEFAULT_K, .c = BAT_DEFAULT_C };
}

void host_battery_set_model(const host_battery_t *battery)
{
	s.battery = *battery;
	s.battery_is_model = true;
	s.drawn_mah = 0.0;
}

double host_battery_mv(void)
{
	double used, mv;

	if (s.battery_open) {
		return (host_charger_current_ma() > 0.0) ? HOST_CHARGER_OPEN_MV : 0.0;
	}
	if (!s.battery_is_model) {
		return s.battery_mv;
	}
	used = s.drawn_mah / s.battery.capacity_mah;
	if (used > 1.0) {
		used = 1.0 + (used - 1.0) * 20.0;
	}
	mv = s.battery.full_mv - (s.battery.full_mv - s.battery.empty_mv) * used
			+ (host_charger_current_ma() - host_load_current_ma())
			* s.battery.resistance_mohm / 1000.0;
	return fmax(mv, 0.0);
}

double host_battery_drawn_mah(void)
{
	return s.drawn_mah;
}

hal_status_t hal_load_set_duty(uint16_t duty)
{
	if (s.unsupported[HOST_FEATURE_LOAD]) {
		return HAL_STATUS_UNSUPPORTED;
	}
	if (use_up(&s.load_failures)) {
		return HAL_STATUS_ERROR;
	}
	s.duty = (duty > HAL_LOAD_DUTY_MAX) ? HAL_LOAD_DUTY_MAX : duty;
	if (s.duty > s.max_duty) {
		s.max_duty = s.duty;
	}
	s.shoot_through |= (s.duty > 0 && s.chg_duty > 0);
	return s.emergency ? HAL_STATUS_ERROR : HAL_STATUS_OK;
}

hal_status_t hal_charger_set_duty(uint16_t duty)
{
	if (s.unsupported[HOST_FEATURE_CHARGER]) {
		return HAL_STATUS_UNSUPPORTED;
	}
	if (use_up(&s.chg_failures)) {
		return HAL_STATUS_ERROR;
	}
	s.chg_duty = (duty > HAL_LOAD_DUTY_MAX) ? HAL_LOAD_DUTY_MAX : duty;
	if (s.chg_duty > s.chg_max_duty) {
		s.chg_max_duty = s.chg_duty;
	}
	s.shoot_through |= (s.duty > 0 && s.chg_duty > 0);
	return s.emergency ? HAL_STATUS_ERROR : HAL_STATUS_OK;
}

uint16_t host_charger_duty(void)
{
	return s.chg_duty;
}

uint16_t host_charger_max_duty(void)
{
	return s.chg_max_duty;
}

void host_charger_fail(uint32_t count)
{
	s.chg_failures = count;
}

void host_battery_set_connected(bool connected)
{
	s.battery_open = !connected;
}

bool host_was_shoot_through(void)
{
	return s.shoot_through;
}

void host_temperature_set(double celsius)
{
	s.celsius = celsius;
}

void host_vref_set(double mv, hal_status_t measurable)
{
	s.vref_mv = mv;
	s.vref_status = measurable;
}

hal_status_t hal_adc_vref_mv(uint32_t *mv)
{
	if (s.vref_status == HAL_STATUS_OK) {
		host_advance_us(9u * HOST_ADC_US);
		*mv = (uint32_t)(s.vref_mv + 0.5);
	}
	return s.vref_status;
}

void hal_emergency_off(void)
{
	s.emergency = true;
}

uint16_t host_load_duty(void)
{
	return s.duty;
}

uint16_t host_load_max_duty(void)
{
	return s.max_duty;
}

bool host_load_emergency(void)
{
	return s.emergency;
}

void host_load_fail(uint32_t count)
{
	s.load_failures = count;
}

/* ---- ADC ----------------------------------------------------------------- */

static uint16_t to_raw(double fraction)
{
	double raw = floor(fraction * HAL_ADC_FULL_SCALE + 0.5);

	return (uint16_t)fmin(fmax(raw, 0.0), HAL_ADC_FULL_SCALE);
}

hal_status_t hal_adc_read(hal_adc_channel_t channel, uint16_t *raw)
{
	if ((unsigned)channel >= HAL_ADC_COUNT
			|| s.unsupported[channel == HAL_ADC_CAP ? HOST_FEATURE_ADC_CAP
					: HOST_FEATURE_ADC_BATTERY]) {
		return HAL_STATUS_UNSUPPORTED;
	}
	if (use_up(&s.adc_failures[channel])) {
		host_advance_us(s.adc_status[channel] == HAL_STATUS_TIMEOUT
				? HOST_ADC_TIMEOUT_US : HOST_ADC_US);
		return s.adc_status[channel];
	}

	host_advance_us(HOST_ADC_US); /* the input is held at the end */
	if (channel == HAL_ADC_BATTERY) {
		*raw = to_raw(host_battery_mv() * BAT_DIVIDER_DEN / BAT_DIVIDER_NUM
				/ s.vref_mv);
	} else if (channel == HAL_ADC_TEMPERATURE) {
		double ohm = NTC_OHM_AT_25C * exp(NTC_BETA
				* (1.0 / (s.celsius + 273.15) - 1.0 / 298.15));

		*raw = isnan(s.celsius) ? HAL_ADC_FULL_SCALE
				: to_raw(ohm / (ohm + NTC_PULLUP_OHM));
	} else {
		/* The ESR divides the pulse voltage at the node. */
		double node = (s.cap_drive == HAL_CAP_PULSE)
				? 1.0 - (1.0 - s.cap_v) * (double)CAP_R_PULSE_OHM
						/ ((double)CAP_R_PULSE_OHM + s.cap_esr_ohm)
				: s.cap_v;

		*raw = (s.cap_hold_raw >= 0) ? (uint16_t)s.cap_hold_raw
				: to_raw(node);
	}
	return HAL_STATUS_OK;
}

void host_adc_fail(hal_adc_channel_t channel, hal_status_t status,
		uint32_t count)
{
	s.adc_status[channel] = status;
	s.adc_failures[channel] = count;
}

/* ---- display bus --------------------------------------------------------- */

hal_status_t hal_i2c_write(uint8_t addr, const uint8_t *data, size_t len)
{
	uint32_t break_after = s.i2c_break_after;

	if (use_up(&s.i2c_failures)) {
		host_advance_us(s.i2c_status == HAL_STATUS_TIMEOUT
				? HOST_I2C_TIMEOUT_US : HOST_I2C_BYTE_US);
		return s.i2c_status;
	}
	host_advance_us(HOST_I2C_BYTE_US);
	if (!s.lcd_present || addr != s.lcd_addr) {
		return HAL_STATUS_ERROR;
	}

	s.i2c_break_after = HOST_FOREVER;
	for (size_t i = 0; i < len; i++) {
		if (i >= break_after) {
			return HAL_STATUS_ERROR;
		}
		host_advance_us(HOST_I2C_BYTE_US);
		lcd_emu_write(data[i], s.now_us);
	}
	return HAL_STATUS_OK;
}

void host_i2c_fail(hal_status_t status, uint32_t count)
{
	s.i2c_status = status;
	s.i2c_failures = count;
}

void host_i2c_fail_after_bytes(uint32_t bytes)
{
	s.i2c_break_after = bytes;
}

void host_lcd_set_present(bool present)
{
	if (present && !s.lcd_present) {
		lcd_emu_power_up(s.now_us);
	}
	s.lcd_present = present;
}

void host_lcd_set_address(uint8_t addr)
{
	s.lcd_addr = addr;
}

/* ---- capacitor ----------------------------------------------------------- */

hal_status_t hal_cap_drive(hal_cap_drive_t drive)
{
	if (s.unsupported[HOST_FEATURE_CAP_DRIVE]
			|| (unsigned)drive > HAL_CAP_PULSE) {
		return HAL_STATUS_UNSUPPORTED;
	}
	s.cap_drive = drive;
	return HAL_STATUS_OK;
}

void host_cap_set_pf(double pf)
{
	s.cap_pf = pf;
}

void host_cap_set_stray_pf(double pf)
{
	s.cap_stray_pf = pf;
}

void host_cap_set_leak_ohm(double ohm)
{
	s.cap_leak_ohm = ohm;
}

void host_cap_set_short(bool shorted)
{
	s.cap_short = shorted;
}

void host_cap_set_esr_ohm(double ohm)
{
	s.cap_esr_ohm = ohm;
}

void host_cap_set_voltage(double fraction)
{
	s.cap_v = fraction;
}

void host_cap_hold_raw(int raw)
{
	s.cap_hold_raw = raw;
}

double host_cap_voltage(void)
{
	return s.cap_v;
}

hal_cap_drive_t host_cap_drive_state(void)
{
	return s.cap_drive;
}

/* ---- frequency ----------------------------------------------------------- */

hal_status_t hal_freq_start(hal_freq_mode_t mode)
{
	if (s.unsupported[mode == HAL_FREQ_COUNT ? HOST_FEATURE_FREQ_COUNT
			: HOST_FEATURE_FREQ_PERIOD]) {
		return HAL_STATUS_UNSUPPORTED;
	}
	s.freq_mode = mode;
	s.freq_start_us = s.now_us;
	s.freq_edges = 0;
	s.freq_first_us = 0.0;
	s.freq_last_us = 0.0;
	s.freq_overrun = false;
	s.freq_running = true;
	return HAL_STATUS_OK;
}

hal_status_t hal_freq_stop(hal_freq_sample_t *sample)
{
	if (!s.freq_running) {
		return HAL_STATUS_ERROR;
	}
	s.freq_running = false;
	if (s.freq_mode == HAL_FREQ_COUNT) {
		*sample = (hal_freq_sample_t){ .periods = s.freq_edges,
				.ticks = (uint32_t)(s.now_us - s.freq_start_us),
				.tick_hz = 1000000u };
	} else {
		const double ticks_per_us = HOST_FREQ_TIMER_HZ / 1e6;
		uint64_t first = (uint64_t)(s.freq_first_us * ticks_per_us);
		uint64_t last = (uint64_t)(s.freq_last_us * ticks_per_us);

		*sample = (hal_freq_sample_t){
				.periods = (s.freq_edges > 0) ? s.freq_edges - 1u : 0u,
				.ticks = (uint32_t)(last - first),
				.tick_hz = HOST_FREQ_TIMER_HZ,
				.overrun = s.freq_overrun };
	}
	return HAL_STATUS_OK;
}

void host_freq_set_hz(double hz)
{
	s.freq_hz = hz;
}

void host_freq_set_period_limits(double filter_hz, double overrun_hz)
{
	s.freq_filter_hz = filter_hz;
	s.freq_overrun_hz = overrun_hz;
}

bool host_freq_running(void)
{
	return s.freq_running;
}
