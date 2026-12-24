/*
 * battery.h - what the charger and the discharge test measure on the battery
 */
#ifndef INC_BATTERY_H_
#define INC_BATTERY_H_

#include <stdbool.h>
#include <stdint.h>

/* Averaged battery voltage. False if the ADC failed. */
bool battery_read_mv(uint32_t *mv);

/* Battery temperature in 0.1 degC from the NTC. False if the ADC failed or the
 * sensor is open or shorted. */
bool battery_read_temperature(int16_t *deci_c);

#endif /* INC_BATTERY_H_ */
