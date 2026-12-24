/*
 * cap_meter.h - capacitance from the RC charging curve, without any UI
 *
 * Circuit: the capacitor sits between the node and GND; 10 kOhm in series from
 * the node protect the ADC pin. Two GPIOs reach the
 * same node through CAP_R_LOW_OHM and CAP_R_HIGH_OHM, and a transistor connects
 * it to the supply through CAP_R_PULSE_OHM for the ESR measurement.
 */
#ifndef INC_CAP_METER_H_
#define INC_CAP_METER_H_

#include <stdbool.h>
#include <stdint.h>

typedef enum {
	CAP_METER_WAIT = 0,
	CAP_METER_OK,
	CAP_METER_OVER_RANGE,   /* too large, shorted or leaky */
	CAP_METER_NOT_EMPTY,    /* cannot be discharged */
	CAP_METER_ADC_ERROR,
	CAP_METER_UNSUPPORTED
} cap_meter_state_t;

void cap_meter_start(uint32_t now);
void cap_meter_stop(void);
/* May busy-wait for up to CAP_BURST_US to time a fast charge. */
void cap_meter_tick(uint32_t now);
cap_meter_state_t cap_meter_state(void);
/* Picofarads with the zero offset removed. Only valid in CAP_METER_OK. */
float cap_meter_picofarads(void);
/* Equivalent series resistance. False if the part is too small to tell. */
bool cap_meter_esr(float *ohm);
/* Take the present (small) reading as the stray capacitance of the leads. */
void cap_meter_zero(void);
bool cap_meter_can_zero(void);

#endif /* INC_CAP_METER_H_ */
