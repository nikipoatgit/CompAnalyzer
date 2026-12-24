/*
 * battery.c - battery voltage and temperature
 */
#include "battery.h"
#include <math.h>
#include "app_config.h"
#include "hal.h"

static hal_status_t read_sum(hal_adc_channel_t channel, uint32_t *sum)
{
	*sum = 0;
	for (uint32_t i = 0; i < BAT_ADC_AVERAGE; i++) {
		uint16_t raw;
		hal_status_t status = hal_adc_read(channel, &raw);

		if (status != HAL_STATUS_OK) {
			return status;
		}
		*sum += raw;
	}
	return HAL_STATUS_OK;
}

battery_read_t battery_read_mv(uint32_t *mv)
{
	const uint64_t denominator = (uint64_t)HAL_ADC_FULL_SCALE
			* BAT_ADC_AVERAGE * BAT_DIVIDER_DEN;
	uint32_t vref_mv = BAT_ADC_VREF_MV;
	uint32_t sum;
	hal_status_t status = hal_adc_vref_mv(&vref_mv);

	if (status != HAL_STATUS_OK && status != HAL_STATUS_UNSUPPORTED) {
		return BATTERY_READ_FAILED;
	}
	status = read_sum(HAL_ADC_BATTERY, &sum);
	if (status != HAL_STATUS_OK) {
		return (status == HAL_STATUS_UNSUPPORTED) ? BATTERY_READ_UNSUPPORTED
				: BATTERY_READ_FAILED;
	}
	*mv = (uint32_t)(((uint64_t)sum * vref_mv * BAT_DIVIDER_NUM
			+ denominator / 2u) / denominator);
	return (sum >= (uint32_t)BAT_SATURATED_RAW * BAT_ADC_AVERAGE)
			? BATTERY_READ_TOO_HIGH : BATTERY_READ_OK;
}

bool battery_scale_is_known(void)
{
	uint32_t vref_mv;

	return !BAT_ADC_VREF_ASSUMED
			|| hal_adc_vref_mv(&vref_mv) == HAL_STATUS_OK;
}

bool battery_read_temperature(int16_t *deci_c)
{
	const float full = (float)HAL_ADC_FULL_SCALE * (float)BAT_ADC_AVERAGE;
	uint32_t sum;

	if (read_sum(HAL_ADC_TEMPERATURE, &sum) != HAL_STATUS_OK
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
