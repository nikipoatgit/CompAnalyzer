/*
 * discharge.h - battery discharge (capacity) test, without any UI
 *
 * There is no current sensor: the current is open loop, set through the
 * calibration duty = k * I[mA] / 10000 + c. Capacity is the integral of the
 * nominal current of the PWM duty, so it is only as good as k and c.
 */
#ifndef INC_DISCHARGE_H_
#define INC_DISCHARGE_H_

#include <stdint.h>

typedef enum {
	DISCHARGE_CC = 0, /* constant current */
	DISCHARGE_CP      /* constant power */
} discharge_mode_t;

typedef struct {
	discharge_mode_t mode;
	uint16_t i_set_ma;  /* used in CC mode */
	uint16_t p_set_mw;  /* used in CP mode */
	uint16_t cutoff_cv; /* 300 = 3.00 V */
	uint16_t k;
	uint16_t c;
} discharge_config_t;

typedef enum {
	DISCHARGE_IDLE = 0,
	DISCHARGE_RUNNING,
	DISCHARGE_DONE,           /* cutoff voltage reached */
	DISCHARGE_STOPPED,        /* stopped by the user */
	DISCHARGE_REFUSED_LOW,    /* not started: already below cutoff */
	DISCHARGE_REFUSED_HIGH,   /* not started: voltage above range */
	DISCHARGE_UNSUPPORTED,    /* not started: the board cannot do it */
	DISCHARGE_REFUSED_CONFIG, /* not started: setpoint or k/c unusable */
	DISCHARGE_FAULT_ADC,
	DISCHARGE_FAULT_LOAD,
	DISCHARGE_FAULT_HOT,
	DISCHARGE_FAULT_HIGH      /* voltage above the measuring range */
} discharge_state_t;

typedef struct {
	discharge_state_t state;
	uint16_t v_cv;       /* last measured voltage */
	uint16_t i_ma;       /* current being drawn now, after limiting */
	uint32_t elapsed_ms;
	uint32_t mah;
	uint32_t mwh;
} discharge_status_t;

/* Checks everything, then switches the load on. Returns the new state. */
discharge_state_t discharge_start(const discharge_config_t *config,
		uint32_t now);
/* Call every main-loop pass; does nothing unless a test is running. */
void discharge_tick(uint32_t now);
/* Switches the load off at once. Harmless if no test is running. */
void discharge_stop(uint32_t now);
const discharge_status_t *discharge_status(void);

#endif /* INC_DISCHARGE_H_ */
