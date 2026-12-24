/*
 * cap_meter.c - capacitance from the RC charging curve, without any UI
 *
 * While charging, v(t) = FS - (FS - v0) * exp(-t / RC). Any single sample
 * (t, v) therefore gives C = t / (R * ln((FS - v0) / (FS - v))). Because the
 * actual t and v are used, it does not matter exactly when the sample is taken,
 * and since the ADC reference and the drive level are the same supply, that
 * supply cancels out.
 */
#include "cap_meter.h"
#include <math.h>
#include <stdbool.h>
#include "app_config.h"
#include "hal.h"

typedef enum {
	PHASE_STOPPED = 0,
	PHASE_PAUSE,
	PHASE_DISCHARGE,
	PHASE_CHARGE,
	PHASE_ESR
} phase_t;

static cap_meter_state_t s_state;
static phase_t s_phase;
static bool s_high_range;
static uint32_t s_phase_tick;  /* ms */
static uint32_t s_charge_us;   /* start of the charge */
static uint16_t s_start_raw;
static bool s_low_too_fast;    /* the low range has been tried */
static uint16_t s_window_raw;  /* reading when the discharge window began */
static float s_picofarads;
static float s_zero_pf;
static float s_esr_ohm;
static float s_esr_sum;
static uint8_t s_esr_pulses;

static void complete(cap_meter_state_t state, uint32_t now);

static void adc_failed(hal_status_t status, uint32_t now)
{
	complete(status == HAL_STATUS_UNSUPPORTED ? CAP_METER_UNSUPPORTED
			: CAP_METER_ADC_ERROR, now);
}

static void begin_discharge(uint32_t now)
{
	s_phase = PHASE_DISCHARGE;
	s_phase_tick = now;
	s_window_raw = HAL_ADC_FULL_SCALE;
	if (hal_cap_drive(HAL_CAP_DISCHARGE) != HAL_STATUS_OK) {
		s_phase = PHASE_STOPPED;
		s_state = CAP_METER_UNSUPPORTED;
	}
}

/* End a measurement and leave the capacitor discharging. */
static void complete(cap_meter_state_t state, uint32_t now)
{
	(void)hal_cap_drive(HAL_CAP_DISCHARGE);
	s_state = state;
	s_low_too_fast = false;
	s_phase = PHASE_PAUSE;
	s_phase_tick = now;
}

static void begin_esr(uint32_t now)
{
	(void)hal_cap_drive(HAL_CAP_DISCHARGE);
	s_phase = PHASE_ESR;
	s_phase_tick = now;
	s_window_raw = HAL_ADC_FULL_SCALE;
	s_esr_pulses = 0;
	s_esr_sum = 0.0f;
}

static void use_high_range(uint32_t now)
{
	s_high_range = true;
	s_low_too_fast = true;
	begin_discharge(now);
}

static void use_low_range(uint32_t now)
{
	s_high_range = false;
	if (s_low_too_fast) {
		/* Too fast for one range and too slow for the other: no capacitor
		 * does that, but a leaky one or a resistor does. */
		complete(CAP_METER_OVER_RANGE, now);
	} else {
		begin_discharge(now);
	}
}

static void evaluate(uint16_t raw, uint32_t elapsed_us, uint32_t now)
{
	if (!s_high_range && elapsed_us < CAP_MIN_LOW_US) {
		use_high_range(now);
		return;
	}
	if (s_high_range && elapsed_us > CAP_MAX_HIGH_US) {
		use_low_range(now);
		return;
	}

	if (raw >= CAP_SATURATED_RAW && elapsed_us >= CAP_BURST_US) {
		begin_discharge(now); /* the main loop was late: measure again */
		return;
	}
	if (raw >= CAP_SATURATED_RAW) {
		s_picofarads = 0.0f; /* charged before the first sample: no part */
	} else {
		float ohm = s_high_range ? CAP_R_HIGH_OHM : CAP_R_LOW_OHM;
		float full = (float)HAL_ADC_FULL_SCALE;
		float ratio = (full - (float)s_start_raw) / (full - (float)raw);

		/* us / ohm = uF = 1e6 pF */
		s_picofarads = (float)elapsed_us * 1.0e6f / (ohm * logf(ratio));
	}
	if (s_picofarads >= CAP_ESR_MIN_PF) {
		begin_esr(now);
		return;
	}
	s_esr_ohm = -1.0f;
	complete(CAP_METER_OK, now);
}

static void begin_charge(uint16_t raw, uint32_t now)
{
	s_start_raw = raw;
	s_phase = PHASE_CHARGE;
	s_phase_tick = now;
	(void)hal_cap_drive(s_high_range ? HAL_CAP_CHARGE_HIGH
			: HAL_CAP_CHARGE_LOW);
	s_charge_us = hal_micros();
}

static void tick_charge(uint32_t now)
{
	uint32_t burst_start = hal_micros();
	uint16_t raw;
	hal_status_t status;

	do {
		status = hal_adc_read(HAL_ADC_CAP, &raw);
		if (status != HAL_STATUS_OK) {
			adc_failed(status, now);
			return;
		}
		uint32_t elapsed_us = hal_micros() - s_charge_us;

		if (raw >= CAP_TARGET_RAW) {
			evaluate(raw, elapsed_us, now);
			return;
		}
	} while (hal_micros() - burst_start < CAP_BURST_US);

	if (s_high_range && hal_micros() - s_charge_us > CAP_MAX_HIGH_US) {
		use_low_range(now);
	} else if (now - s_phase_tick >= CAP_CHARGE_TIMEOUT_MS) {
		complete(CAP_METER_OVER_RANGE, now);
	}
}

/* True when the capacitor is empty. A big one may take minutes, so give up only
 * if the voltage has stopped falling. */
static bool is_empty(uint16_t raw, uint32_t now)
{
	if (raw <= CAP_DISCHARGED_RAW) {
		return true;
	}
	if (s_window_raw == HAL_ADC_FULL_SCALE) {
		s_window_raw = raw;
	}
	if (now - s_phase_tick >= CAP_DISCHARGE_TIMEOUT_MS) {
		if (raw < s_window_raw - s_window_raw / 8u) {
			s_phase_tick = now;
			s_window_raw = raw;
		} else {
			complete(CAP_METER_NOT_EMPTY, now);
		}
	}
	return false;
}

static void tick_discharge(uint32_t now)
{
	uint16_t raw;
	hal_status_t status;

	status = hal_adc_read(HAL_ADC_CAP, &raw);
	if (status != HAL_STATUS_OK) {
		adc_failed(status, now);
	} else if (is_empty(raw, now)) {
		begin_charge(raw, now);
		tick_charge(now);
	}
}

/*
 * Just after switching on, (FS - v) / (FS - v0) = R / (R + ESR) * exp(-t / tau)
 * with tau = (R + ESR) * C. C is known by now, so one sample gives the ESR;
 * tau depends on it only weakly and a few iterations settle that.
 */
static float esr_from_sample(uint16_t v0, uint16_t v, uint32_t elapsed_us)
{
	float full = (float)HAL_ADC_FULL_SCALE;
	float remaining = (full - (float)v) / (full - (float)v0);
	float microfarads = s_picofarads * 1.0e-6f;
	float total = CAP_R_PULSE_OHM;

	for (int i = 0; i < 4; i++) {
		total = CAP_R_PULSE_OHM
				* expf(-(float)elapsed_us / (total * microfarads)) / remaining;
	}
	return total - CAP_R_PULSE_OHM;
}

/* One pulse per discharged pass; the average of all pulses is the result. */
static void tick_esr(uint32_t now)
{
	uint16_t v0;
	uint16_t v;
	uint32_t start_us;
	uint32_t elapsed_us;
	hal_status_t status;

	status = hal_adc_read(HAL_ADC_CAP, &v0);
	if (status != HAL_STATUS_OK) {
		adc_failed(status, now);
		return;
	}
	if (!is_empty(v0, now)) {
		return;
	}

	(void)hal_cap_drive(HAL_CAP_PULSE);
	start_us = hal_micros();
	status = hal_adc_read(HAL_ADC_CAP, &v);
	elapsed_us = hal_micros() - start_us;
	(void)hal_cap_drive(HAL_CAP_DISCHARGE);

	if (status != HAL_STATUS_OK) {
		adc_failed(status, now);
		return;
	}
	if (v >= CAP_SATURATED_RAW) {
		v = CAP_SATURATED_RAW;
	}
	s_esr_sum += esr_from_sample(v0, v, elapsed_us);
	if (++s_esr_pulses >= CAP_ESR_PULSES) {
		s_esr_ohm = s_esr_sum / (float)CAP_ESR_PULSES;
		if (s_esr_ohm < 0.0f) {
			s_esr_ohm = 0.0f;
		}
		complete(CAP_METER_OK, now);
	}
	s_phase_tick = now;
}

void cap_meter_start(uint32_t now)
{
	s_state = CAP_METER_WAIT;
	s_high_range = false;
	s_low_too_fast = false;
	s_esr_ohm = -1.0f;
	begin_discharge(now);
}

void cap_meter_stop(void)
{
	if (s_phase != PHASE_STOPPED) {
		(void)hal_cap_drive(HAL_CAP_OFF);
		s_phase = PHASE_STOPPED;
	}
}

void cap_meter_tick(uint32_t now)
{
	switch (s_phase) {
	case PHASE_PAUSE:
		if (now - s_phase_tick >= CAP_PAUSE_MS) {
			begin_discharge(now);
		}
		break;
	case PHASE_DISCHARGE:
		tick_discharge(now);
		break;
	case PHASE_CHARGE:
		tick_charge(now);
		break;
	case PHASE_ESR:
		tick_esr(now);
		break;
	case PHASE_STOPPED:
	default:
		break;
	}
}

cap_meter_state_t cap_meter_state(void)
{
	return s_state;
}

float cap_meter_picofarads(void)
{
	float value = s_picofarads - s_zero_pf;

	return (value > 0.0f) ? value : 0.0f;
}

bool cap_meter_esr(float *ohm)
{
	if (s_state != CAP_METER_OK || s_esr_ohm < 0.0f) {
		return false;
	}
	*ohm = s_esr_ohm;
	return true;
}

bool cap_meter_can_zero(void)
{
	return s_state == CAP_METER_OK && s_picofarads <= CAP_ZERO_MAX_PF;
}

void cap_meter_zero(void)
{
	if (cap_meter_can_zero()) {
		s_zero_pf = s_picofarads;
	}
}
