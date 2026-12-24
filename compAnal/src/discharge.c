/*
 * discharge.c - battery discharge (capacity) test, without any UI
 */
#include "discharge.h"
#include "app_config.h"
#include "battery.h"
#include "hal.h"

#define UA_MS_PER_MAH 3600000000ull     /* 1 mAh = 3.6e9 uA*ms */
#define MA_CV_MS_PER_MWH 360000000ull   /* 1 mWh = 3.6e8 mA*10mV*ms */

static discharge_config_t s_config;
static discharge_status_t s_status;
static uint32_t s_i_ua;    /* present current */
static uint64_t s_charge;  /* uA * ms */
static uint64_t s_energy;  /* mA * 10 mV * ms */
static uint32_t s_last_tick;
static uint8_t s_low_samples;
static uint8_t s_adc_failures;
static uint8_t s_hot_samples;

static battery_read_t read_voltage(uint16_t *v_cv)
{
	uint32_t mv = 0;
	battery_read_t result = battery_read_mv(&mv);

	if (result != BATTERY_READ_FAILED) {
		*v_cv = (uint16_t)((mv + 5u) / 10u);
	}
	return result;
}

/* A test without a sensor is allowed, so a missing one counts as cool. */
static bool too_hot(void)
{
	int16_t deci_c;

	return battery_read_temperature(&deci_c) && deci_c > BAT_TEMP_MAX_DC;
}

static uint32_t wanted_current_ma(uint16_t v_cv)
{
	uint32_t i_ma = s_config.i_set_ma;
	uint32_t limit = BAT_I_MAX_MA;
	uint32_t power_limit;

	if (v_cv == 0) {
		return 0;
	}
	/* mW / (10 mV) * 100 = mA */
	if (s_config.mode == DISCHARGE_CP) {
		i_ma = (uint32_t)s_config.p_set_mw * 100u / v_cv;
	}
	power_limit = (uint32_t)BAT_P_MAX_MW * 100u / v_cv;
	if (power_limit < limit) {
		limit = power_limit;
	}
	return (i_ma < limit) ? i_ma : limit;
}

/* The PWM has coarse steps and a limited range. Round down, never above the
 * request, and remember the current that the duty really stands for, so that
 * the capacity stays honest. */
static bool apply_current(uint32_t i_ma)
{
	uint32_t steps = s_config.k * i_ma / 10000u;
	uint32_t max_steps = (s_config.c < HAL_LOAD_DUTY_MAX)
			? HAL_LOAD_DUTY_MAX - s_config.c : 0u;

	if (steps > max_steps) {
		steps = max_steps;
	}
	if (hal_load_set_duty((uint16_t)(steps > 0u ? steps + s_config.c : 0u))
			!= HAL_STATUS_OK) {
		return false;
	}
	s_i_ua = (steps > 0u) ? (uint32_t)(steps * 10000000ull / s_config.k) : 0u;
	s_status.i_ma = (uint16_t)((s_i_ua + 500u) / 1000u);
	return true;
}

static void finish(discharge_state_t state)
{
	hal_status_t status = hal_load_set_duty(0);

	if (status == HAL_STATUS_UNSUPPORTED
			&& s_status.state != DISCHARGE_RUNNING) {
		state = DISCHARGE_UNSUPPORTED;
	} else if (status != HAL_STATUS_OK) {
		hal_emergency_off();
		state = DISCHARGE_FAULT_LOAD;
	}
	s_i_ua = 0;
	s_status.i_ma = 0;
	s_status.state = state;
}

/* Account for the time since the last call at the present current. */
static void integrate(uint32_t now)
{
	uint32_t dt = now - s_last_tick;
	uint64_t charge = (uint64_t)s_i_ua * dt;

	s_last_tick = now;
	s_status.elapsed_ms += dt;
	s_charge += charge;
	s_energy += charge * s_status.v_cv / 1000u;
	s_status.mah = (uint32_t)(s_charge / UA_MS_PER_MAH);
	s_status.mwh = (uint32_t)(s_energy / MA_CV_MS_PER_MWH);
}

discharge_state_t discharge_start(const discharge_config_t *config,
		uint32_t now)
{
	battery_read_t voltage;
	hal_status_t status;

	if (s_status.state == DISCHARGE_RUNNING) {
		return s_status.state;
	}

	s_config = *config;
	s_status = (discharge_status_t){ .state = DISCHARGE_IDLE };
	s_charge = 0;
	s_energy = 0;
	s_low_samples = 0;
	s_adc_failures = 0;
	s_hot_samples = 0;
	s_last_tick = now;

	/* Never discharge the charger. A board without one is fine. */
	status = hal_charger_set_duty(0);
	if (status != HAL_STATUS_OK && status != HAL_STATUS_UNSUPPORTED) {
		hal_emergency_off();
		finish(DISCHARGE_FAULT_LOAD);
		return s_status.state;
	}
	voltage = read_voltage(&s_status.v_cv);
	if (voltage != BATTERY_READ_OK) {
		finish(voltage == BATTERY_READ_TOO_HIGH ? DISCHARGE_REFUSED_HIGH
				: voltage == BATTERY_READ_UNSUPPORTED ? DISCHARGE_UNSUPPORTED
				: DISCHARGE_FAULT_ADC);
		return s_status.state;
	}
	if (s_status.v_cv < s_config.cutoff_cv || s_status.v_cv == 0) {
		finish(DISCHARGE_REFUSED_LOW);
		return s_status.state;
	}
	if (!apply_current(wanted_current_ma(s_status.v_cv))) {
		finish(DISCHARGE_FAULT_LOAD);
		return s_status.state;
	}
	if (s_status.i_ma == 0) {
		finish(DISCHARGE_REFUSED_CONFIG);
		return s_status.state;
	}
	s_status.state = DISCHARGE_RUNNING;
	return s_status.state;
}

void discharge_tick(uint32_t now)
{
	uint16_t v_cv;
	battery_read_t voltage;

	if (s_status.state != DISCHARGE_RUNNING
			|| now - s_last_tick < BAT_SAMPLE_PERIOD_MS) {
		return;
	}
	integrate(now);

	voltage = read_voltage(&v_cv);
	if (voltage != BATTERY_READ_OK) {
		if (++s_adc_failures >= BAT_ADC_FAIL_LIMIT) {
			finish(voltage == BATTERY_READ_TOO_HIGH ? DISCHARGE_FAULT_HIGH
					: DISCHARGE_FAULT_ADC);
		}
		return;
	}
	s_adc_failures = 0;
	s_status.v_cv = v_cv;

	s_hot_samples = too_hot() ? (uint8_t)(s_hot_samples + 1u) : 0u;
	if (s_hot_samples >= BAT_CUTOFF_SAMPLES) {
		finish(DISCHARGE_FAULT_HOT);
		return;
	}

	if (v_cv < s_config.cutoff_cv || v_cv == 0) {
		if (++s_low_samples >= BAT_CUTOFF_SAMPLES) {
			finish(DISCHARGE_DONE);
		}
		return; /* never raise the CP current on a collapsing battery */
	}
	s_low_samples = 0;

	/* In CC mode too: the power limit depends on the voltage. */
	if (!apply_current(wanted_current_ma(v_cv))) {
		finish(DISCHARGE_FAULT_LOAD);
	}
}

void discharge_stop(uint32_t now)
{
	if (s_status.state == DISCHARGE_RUNNING) {
		integrate(now);
		finish(DISCHARGE_STOPPED);
	}
}

const discharge_status_t *discharge_status(void)
{
	return &s_status;
}
