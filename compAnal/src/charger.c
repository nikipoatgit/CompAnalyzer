/*
 * charger.c - single lithium cell charger (CC/CV), without any UI
 */
#include "charger.h"
#include "app_config.h"
#include "battery.h"
#include "hal.h"

#define MA_MS_PER_MAH 3600000ull
#define MS_PER_HOUR 3600000u

_Static_assert(CHG_K * CHG_I_MAX_MA / 10000u + CHG_C <= HAL_LOAD_DUTY_MAX,
		"CHG_I_MAX_MA is not reachable with CHG_K and CHG_C");

static charger_config_t s_config;
static charger_status_t s_status;
static uint64_t s_charge; /* mA * ms */
static uint32_t s_last_tick;
static uint32_t s_taper_ms;
static uint8_t s_bad_adc;
static uint8_t s_bad_voltage;
static uint8_t s_bad_temperature;
static uint8_t s_precharged;

bool charger_is_active(void)
{
	return s_status.state == CHARGER_PRECHARGE || s_status.state == CHARGER_CC
			|| s_status.state == CHARGER_CV;
}

static void finish(charger_state_t state)
{
	hal_status_t status = hal_charger_set_duty(0);

	if (status == HAL_STATUS_UNSUPPORTED && !charger_is_active()) {
		state = CHARGER_UNSUPPORTED;
	} else if (status != HAL_STATUS_OK) {
		hal_emergency_off();
		state = CHARGER_FAULT_HARDWARE;
	}
	s_status.i_ma = 0;
	s_status.state = state;
}

static void apply_current(uint32_t i_ma)
{
	uint32_t duty = (i_ma > 0) ? CHG_K * i_ma / 10000u + CHG_C : 0;

	if (hal_charger_set_duty((uint16_t)duty) != HAL_STATUS_OK) {
		finish(CHARGER_FAULT_HARDWARE);
		return;
	}
	s_status.i_ma = (uint16_t)i_ma;
}

static void integrate(uint32_t now)
{
	uint32_t dt = now - s_last_tick;

	s_last_tick = now;
	s_status.elapsed_ms += dt;
	s_charge += (uint64_t)s_status.i_ma * dt;
	s_status.mah = (uint32_t)(s_charge / MA_MS_PER_MAH);
}

static bool temperature_ok(void)
{
	return battery_read_temperature(&s_status.deci_c)
			&& s_status.deci_c >= CHG_TEMP_MIN_DC
			&& s_status.deci_c <= CHG_TEMP_MAX_DC;
}

charger_state_t charger_start(const charger_config_t *config, uint32_t now)
{
	uint32_t target_mv = config->target_cv * 10u;
	battery_read_t voltage;
	hal_status_t load;

	if (charger_is_active()) {
		return s_status.state;
	}
	s_config = *config;
	s_status = (charger_status_t){ .state = CHARGER_IDLE };
	s_charge = 0;
	s_last_tick = now;
	s_taper_ms = 0;
	s_bad_adc = 0;
	s_bad_voltage = 0;
	s_bad_temperature = 0;
	s_precharged = 0;

	load = hal_load_set_duty(0); /* never charge into the load */
	if (load != HAL_STATUS_OK && load != HAL_STATUS_UNSUPPORTED) {
		hal_emergency_off();
	}
	voltage = battery_read_mv(&s_status.v_mv);
	if (config->target_cv < CHG_TARGET_MIN_CV
			|| config->target_cv > CHG_TARGET_MAX_CV
			|| config->i_set_ma < CHG_I_MIN_MA
			|| config->i_set_ma > CHG_I_MAX_MA
			|| config->max_hours < 1u
			|| config->max_hours > CHG_HOURS_MAX) {
		finish(CHARGER_REFUSED_CONFIG);
	} else if (load != HAL_STATUS_OK && load != HAL_STATUS_UNSUPPORTED) {
		finish(CHARGER_FAULT_HARDWARE);
	} else if (voltage == BATTERY_READ_UNSUPPORTED) {
		finish(CHARGER_UNSUPPORTED);
	} else if (voltage == BATTERY_READ_FAILED) {
		finish(CHARGER_FAULT_ADC);
	} else if (voltage == BATTERY_READ_TOO_HIGH) {
		finish(CHARGER_FAULT_VOLTAGE);
	} else if (!battery_scale_is_known()) {
		finish(CHARGER_UNSUPPORTED);
	} else if (s_status.v_mv < CHG_CELL_MIN_MV) {
		finish(CHARGER_REFUSED_BATTERY);
	} else if (s_status.v_mv >= target_mv) {
		finish(CHARGER_REFUSED_FULL);
	} else if (!temperature_ok()) {
		finish(CHARGER_FAULT_TEMPERATURE);
	} else {
		apply_current(0);
		if (s_status.state == CHARGER_IDLE) {
			s_status.state = (s_status.v_mv < CHG_PRECHARGE_MV)
					? CHARGER_PRECHARGE : CHARGER_CC;
		}
	}
	return s_status.state;
}

/* True as long as charging may continue; otherwise the charger is off. */
static bool still_safe(void)
{
	uint32_t v_mv;
	battery_read_t voltage;

	if (s_status.elapsed_ms >= s_config.max_hours * MS_PER_HOUR
			|| (s_status.state == CHARGER_PRECHARGE
					&& s_status.elapsed_ms >= CHG_PRECHARGE_MAX_MS)) {
		finish(CHARGER_FAULT_TIMEOUT);
		return false;
	}

	voltage = battery_read_mv(&v_mv);
	if (voltage == BATTERY_READ_FAILED
			|| voltage == BATTERY_READ_UNSUPPORTED) {
		if (++s_bad_adc >= BAT_ADC_FAIL_LIMIT) {
			finish(CHARGER_FAULT_ADC);
		}
		return false;
	}
	s_bad_adc = 0;
	s_status.v_mv = v_mv;

	/* A removed cell shows up as a jump to the source's open voltage: act on
	 * the first sample. */
	if (voltage == BATTERY_READ_TOO_HIGH
			|| v_mv > s_config.target_cv * 10u + CHG_OVERVOLTAGE_MV) {
		finish(CHARGER_FAULT_VOLTAGE);
		return false;
	}
	s_bad_voltage = (v_mv < CHG_CELL_MIN_MV) ? (uint8_t)(s_bad_voltage + 1u)
			: 0u;
	if (s_bad_voltage >= CHG_BAD_SAMPLES) {
		finish(CHARGER_FAULT_VOLTAGE);
		return false;
	}

	s_bad_temperature = temperature_ok() ? 0u
			: (uint8_t)(s_bad_temperature + 1u);
	if (s_bad_temperature >= CHG_BAD_SAMPLES) {
		finish(CHARGER_FAULT_TEMPERATURE);
		return false;
	}
	return true;
}

static uint32_t at_least_one(uint32_t value)
{
	return (value > 0u) ? value : 1u;
}

/* Integral control: creep up to the set current, back off above the target. */
static uint32_t next_current(void)
{
	uint32_t target_mv = s_config.target_cv * 10u;
	uint32_t i_ma = s_status.i_ma;
	uint32_t limit = s_config.i_set_ma;

	if (s_status.state == CHARGER_PRECHARGE) {
		limit = at_least_one(limit / CHG_PRECHARGE_DIVISOR);
	}
	if (s_status.v_mv > target_mv) {
		uint32_t step = at_least_one(i_ma / 16u);

		return (i_ma > step) ? i_ma - step : 0u;
	}
	if (s_status.v_mv + CHG_CV_BAND_MV < target_mv) {
		/* quick ramp in CC, gentle once the voltage loop is in charge */
		i_ma += at_least_one(limit
				/ ((s_status.state == CHARGER_CV) ? 256u : 32u));
	}
	return (i_ma < limit) ? i_ma : limit;
}

void charger_tick(uint32_t now)
{
	uint32_t dt = now - s_last_tick;

	if (!charger_is_active() || dt < BAT_SAMPLE_PERIOD_MS) {
		return;
	}
	integrate(now);
	if (!still_safe()) {
		return;
	}

	if (s_status.state == CHARGER_PRECHARGE) {
		/* one disturbed sample must not release the full current */
		s_precharged = (s_status.v_mv >= CHG_PRECHARGE_MV)
				? (uint8_t)(s_precharged + 1u) : 0u;
		if (s_precharged >= CHG_BAD_SAMPLES) {
			s_status.state = CHARGER_CC;
		}
	}
	/* From the lower edge of the band, where the current stops rising. */
	if (s_status.state == CHARGER_CC
			&& s_status.v_mv + CHG_CV_BAND_MV >= s_config.target_cv * 10u) {
		s_status.state = CHARGER_CV;
	}

	apply_current(next_current());

	if (s_status.state == CHARGER_CV) {
		if (s_status.i_ma <= s_config.i_set_ma / CHG_TAPER_DIVISOR) {
			s_taper_ms += dt;
		} else {
			s_taper_ms = 0;
		}
		if (s_taper_ms >= CHG_TAPER_MS) {
			finish(CHARGER_DONE);
		}
	}
}

void charger_stop(uint32_t now)
{
	if (charger_is_active()) {
		integrate(now);
		finish(CHARGER_STOPPED);
	}
}

const charger_status_t *charger_status(void)
{
	return &s_status;
}
