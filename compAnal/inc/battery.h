/*
 * battery.h - what the charger and the discharge test measure on the battery
 */
#ifndef INC_BATTERY_H_
#define INC_BATTERY_H_

#include <stdbool.h>
#include <stdint.h>

typedef enum {
	BATTERY_READ_OK = 0,
	BATTERY_READ_FAILED,  /* ADC error, *mv is not changed */
	BATTERY_READ_UNSUPPORTED, /* the board has no battery input */
	BATTERY_READ_TOO_HIGH /* above the measuring range, *mv is its end */
} battery_read_t;

/* Averaged battery voltage. */
battery_read_t battery_read_mv(uint32_t *mv);

/* False if the voltage scale rests on a guessed ADC reference: good enough to
 * display, not to charge a lithium cell. */
bool battery_scale_is_known(void);

/* Battery temperature in 0.1 degC from the NTC. False if the ADC failed or the
 * sensor is open or shorted. */
bool battery_read_temperature(int16_t *deci_c);

#endif /* INC_BATTERY_H_ */
