/*
 * freq_meter.c - auto-ranging frequency measurement, without any UI
 *
 * High frequencies: count periods during a gate time (resolution 1 / gate).
 * Low frequencies: time a number of whole periods, which stays precise where
 * counting would only see a handful of edges.
 */
#include "freq_meter.h"
#include <stdbool.h>
#include "app_config.h"
#include "hal.h"

static freq_meter_state_t s_state;
static hal_freq_mode_t s_mode;
static uint64_t s_millihertz;
static uint32_t s_gate_tick;
static bool s_running;
static bool s_count_only; /* the port has no PERIOD mode */

static void open_gate(uint32_t now)
{
	hal_status_t status = hal_freq_start(s_mode);

	if (status == HAL_STATUS_UNSUPPORTED && s_mode == HAL_FREQ_PERIOD) {
		s_count_only = true;
		s_mode = HAL_FREQ_COUNT;
		status = hal_freq_start(s_mode);
	}

	s_gate_tick = now;
	s_running = (status == HAL_STATUS_OK);
	if (status == HAL_STATUS_UNSUPPORTED) {
		s_state = FREQ_METER_UNSUPPORTED;
	} else if (status != HAL_STATUS_OK) {
		s_state = FREQ_METER_NO_SIGNAL; /* do not keep showing an old value */
	}
}

void freq_meter_start(uint32_t now)
{
	s_state = FREQ_METER_WAIT;
	s_millihertz = 0;
	s_mode = HAL_FREQ_COUNT;
	s_count_only = false;
	open_gate(now);
}

void freq_meter_stop(void)
{
	hal_freq_sample_t ignored;

	if (s_running) {
		(void)hal_freq_stop(&ignored);
		s_running = false;
	}
}

static void evaluate(const hal_freq_sample_t *sample)
{
	uint64_t millihertz = 0;

	if (sample->periods > 0 && sample->ticks > 0) {
		/* periods * tick_hz * 1000 can exceed 64 bits only above 200 M
		 * periods at 84 MHz, far beyond one gate time. */
		millihertz = (uint64_t)sample->periods * sample->tick_hz * 1000u
				/ sample->ticks;
	}

	if (s_mode == HAL_FREQ_COUNT) {
		if (!s_count_only && millihertz < FREQ_PERIOD_BELOW_HZ * 1000ull) {
			s_mode = HAL_FREQ_PERIOD; /* too coarse, measure again */
			return;
		}
	} else {
		/* Look with COUNT again each time: PERIOD can be blind to a fast
		 * signal that has been connected in the meantime. */
		s_mode = HAL_FREQ_COUNT;
		if (sample->overrun) {
			return;
		}
	}

	s_millihertz = millihertz;
	s_state = (millihertz > 0) ? FREQ_METER_OK : FREQ_METER_NO_SIGNAL;
}

void freq_meter_tick(uint32_t now)
{
	hal_freq_sample_t sample = { 0 };
	uint32_t gate = (s_mode == HAL_FREQ_COUNT) ? FREQ_COUNT_GATE_MS
			: FREQ_PERIOD_GATE_MS;

	if (s_state == FREQ_METER_UNSUPPORTED || now - s_gate_tick < gate) {
		return;
	}
	if (s_running) {
		s_running = false;
		if (hal_freq_stop(&sample) == HAL_STATUS_OK) {
			evaluate(&sample);
		} else {
			s_state = FREQ_METER_NO_SIGNAL;
		}
	}
	open_gate(now);
}

freq_meter_state_t freq_meter_state(void)
{
	return s_state;
}

uint64_t freq_meter_millihertz(void)
{
	return s_millihertz;
}
