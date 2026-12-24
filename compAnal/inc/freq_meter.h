/*
 * freq_meter.h - auto-ranging frequency measurement, without any UI
 */
#ifndef INC_FREQ_METER_H_
#define INC_FREQ_METER_H_

#include <stdint.h>

typedef enum {
	FREQ_METER_WAIT = 0, /* first measurement not finished yet */
	FREQ_METER_OK,
	FREQ_METER_NO_SIGNAL,
	FREQ_METER_UNSUPPORTED
} freq_meter_state_t;

void freq_meter_start(uint32_t now);
void freq_meter_stop(void);
void freq_meter_tick(uint32_t now);
freq_meter_state_t freq_meter_state(void);
/* Millihertz. Only meaningful in state FREQ_METER_OK. */
uint64_t freq_meter_millihertz(void);

#endif /* INC_FREQ_METER_H_ */
