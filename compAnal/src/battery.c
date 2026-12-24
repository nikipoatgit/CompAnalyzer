/*
 * battery.c - battery voltage and temperature
 */
#include "battery.h"
#include <math.h>
#include "app_config.h"
#include "hal.h"

static bool read_sum(hal_adc_channel_t channel, uint32_t *sum)
{
	*sum = 0;
	for (uint32_t i = 0; i < BAT_ADC_AVERAGE; i++) {
		uint16_t raw;

		if (hal_adc_read(channel, &raw) != HAL_STATUS_OK) {
			return false;
		}
		*sum += raw;
	}
	return true;
}

bool battery_read_mv(uint32_t *mv)
{
	const uint64_t denominator = (uint64_t)HAL_ADC_FULL_SCALE
			* BAT_ADC_AVERAGE * BAT_DIVIDER_DEN;
	uint32_t sum;

	if (!read_sum(HAL_ADC_BATTERY, &sum)) {
		return false;
	}
	*mv = (uint32_t)(((uint64_t)sum * BAT_ADC_VREF_MV * BAT_DIVIDER_NUM
			+ denominator / 2u) / denominator);
	return true;
}

bool battery_read_temperature(int16_t *deci_c)
{
	const float full = (float)HAL_ADC_FULL_SCALE * (float)BAT_ADC_AVERAGE;
	uint32_t sum;

	if (!read_sum(HAL_ADC_TEMPERATURE, &sum)
			|| sum < NTC_SHORT_RAW * BAT_ADC_AVERAGE
			|| sum > NTC_OPEN_RAW * BAT_ADC_AVERAGE) {
		return false;
	}

	/* NTC from the pin to GND, NTC_PULLUP_OHM from the pin to the supply */
	float ohm = NTC_PULLUP_OHM * (float)sum / (full - (float)sum);
	float kelvin = 1.0f / (1.0f / 298.15f
			+ logf(ohm / NTC_OHM_AT_25C) / NTC_BETA);

	*deci_c = (int16_t)lroundf((kelvin - 273.15f) * 10.0f);
	return true;
}
