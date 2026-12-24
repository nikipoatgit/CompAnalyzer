/*
 * discharge.c - battery discharge (capacity) test, without any UI
 */
#include "discharge.h"
#include "app_config.h"
#include "battery.h"
#include "hal.h"

#define MA_MS_PER_MAH 3600000ull        /* 1 mAh = 3 600 000 mA*ms */
#define MA_CV_MS_PER_MWH 360000000ull   /* 1 mWh = 360 000 000 mA*10mV*ms */

static discharge_config_t s_config;
static discharge_status_t s_status;
static uint64_t s_charge;  /* mA * ms */
static uint64_t s_energy;  /* mA * 10 mV * ms */
static uint32_t s_last_tick;
static uint8_t s_low_samples;
static uint8_t s_adc_failures;
static uint8_t s_hot_samples;

static bool read_voltage(uint16_t *v_cv)
{
	uint32_t mv;

	if (!battery_read_mv(&mv)) {
		return false;
	}
	*v_cv = (uint16_t)((mv + 5u) / 10u);
	return true;
}

/* A test without a sensor is allowed, so a missing one counts as cool. */
static bool too_hot(void)
{
	int16_t deci_c;

	return battery_read_temperature(&deci_c) && deci_c > BAT_TEMP_MAX_DC;
}

/* Largest current the PWM can express with this calibration. */
static uint32_t current_limit_ma(void)
{
	uint32_t limit;

	if (s_config.k == 0 || s_config.c >= HAL_LOAD_DUTY_MAX) {
		return 0;
	}
	limit = (HAL_LOAD_DUTY_MAX - s_config.c) * 10000u / s_config.k;
	return (limit < BAT_I_MAX_MA) ? limit : BAT_I_MAX_MA;
}

static uint32_t wanted_current_ma(uint16_t v_cv)
{
	uint32_t i_ma = s_config.i_set_ma;
	uint32_t limit = current_limit_ma();

	if (s_config.mode == DISCHARGE_CP) {
		/* mW / (10 mV) * 100 = mA */
		i_ma = (v_cv > 0) ? s_config.p_set_mw * 100u / v_cv : 0;
	}
	/* Report the limited value, so that the capacity stays honest. */
	return (i_ma < limit) ? i_ma : limit;
}

static bool apply_current(uint32_t i_ma)
{
	uint32_t duty = 0;

	if (i_ma > 0) {
		duty = s_config.k * i_ma / 10000u + s_config.c;
	}
	if (hal_load_set_duty((uint16_t)duty) != HAL_STATUS_OK) {
		return false;
	}
	s_status.i_ma = (uint16_t)i_ma;
	return true;
}

static void finish(discharge_state_t state)
{
	if (hal_load_set_duty(0) != HAL_STATUS_OK) {
		hal_emergency_off();
		state = DISCHARGE_FAULT_LOAD;
	}
	s_status.i_ma = 0;
	s_status.state = state;
}

/* Account for the time since the last call at the present current. */
static void integrate(uint32_t now)
{
	uint32_t dt = now - s_last_tick;
	uint64_t charge = (uint64_t)s_status.i_ma * dt;

	s_last_tick = now;
	s_status.elapsed_ms += dt;
	s_charge += charge;
	s_energy += charge * s_status.v_cv;
	s_status.mah = (uint32_t)(s_charge / MA_MS_PER_MAH);
	s_status.mwh = (uint32_t)(s_energy / MA_CV_MS_PER_MWH);
}

discharge_state_t discharge_start(const discharge_config_t *config,
		uint32_t now)
{
	uint32_t i_ma;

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

	if (hal_charger_set_duty(0) != HAL_STATUS_OK) {
		finish(DISCHARGE_FAULT_LOAD); /* never discharge the charger */
		return s_status.state;
	}
	if (!read_voltage(&s_status.v_cv)) {
		finish(DISCHARGE_FAULT_ADC);
		return s_status.state;
	}
	if (s_status.v_cv < s_config.cutoff_cv || s_status.v_cv == 0) {
		finish(DISCHARGE_REFUSED_LOW);
		return s_status.state;
	}
	i_ma = wanted_current_ma(s_status.v_cv);
	if (i_ma == 0) {
		finish(DISCHARGE_REFUSED_CONFIG);
		return s_status.state;
	}
	if (!apply_current(i_ma)) {
		finish(DISCHARGE_FAULT_LOAD);
		return s_status.state;
	}
	s_status.state = DISCHARGE_RUNNING;
	return s_status.state;
}

void discharge_tick(uint32_t now)
{
	uint16_t v_cv;

	if (s_status.state != DISCHARGE_RUNNING
			|| now - s_last_tick < BAT_SAMPLE_PERIOD_MS) {
		return;
	}
	integrate(now);

	if (!read_voltage(&v_cv)) {
		if (++s_adc_failures >= BAT_ADC_FAIL_LIMIT) {
			finish(DISCHARGE_FAULT_ADC);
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

	if (s_config.mode == DISCHARGE_CP
			&& !apply_current(wanted_current_ma(v_cv))) {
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
