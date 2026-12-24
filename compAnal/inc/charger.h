/*
 * charger.h - single lithium cell charger (CC/CV), without any UI
 *
 * The hardware is a current source set by PWM: duty = k * I[mA] / 10000 + c,
 * plus an enable line. The firmware closes the voltage loop. There is no
 * current sensor, so currents and mAh are nominal values.
 *
 * THIS MUST NOT BE THE ONLY PROTECTION OF A LITHIUM CELL. The board needs an
 * independent protection circuit (e.g. DW01 + MOSFETs), see CLAUDE.md.
 */
#ifndef INC_CHARGER_H_
#define INC_CHARGER_H_

#include <stdbool.h>
#include <stdint.h>

typedef struct {
	uint16_t target_cv; /* 420 = 4.20 V */
	uint16_t i_set_ma;
	uint16_t max_hours; /* safety timer */
} charger_config_t;

typedef enum {
	CHARGER_IDLE = 0,
	CHARGER_PRECHARGE, /* deeply discharged cell, reduced current */
	CHARGER_CC,
	CHARGER_CV,
	CHARGER_DONE,
	CHARGER_STOPPED,         /* by the user */
	CHARGER_REFUSED_BATTERY, /* no cell, or too deeply discharged */
	CHARGER_REFUSED_FULL,    /* already at the target voltage */
	CHARGER_REFUSED_CONFIG,
	CHARGER_UNSUPPORTED,     /* the board has no charger */
	CHARGER_FAULT_VOLTAGE,   /* cell removed, shorted or over-voltage */
	CHARGER_FAULT_TEMPERATURE,
	CHARGER_FAULT_TIMEOUT,
	CHARGER_FAULT_ADC,
	CHARGER_FAULT_HARDWARE
} charger_state_t;

typedef struct {
	charger_state_t state;
	uint32_t v_mv;
	uint16_t i_ma;
	int16_t deci_c;
	uint32_t elapsed_ms;
	uint32_t mah;
} charger_status_t;

/* Checks everything, then starts with zero current. Returns the new state. */
charger_state_t charger_start(const charger_config_t *config, uint32_t now);
/* Call every main-loop pass; does nothing unless charging. */
void charger_tick(uint32_t now);
/* Switches the charger off at once. Harmless if it is not charging. */
void charger_stop(uint32_t now);
bool charger_is_active(void);
const charger_status_t *charger_status(void);

#endif /* INC_CHARGER_H_ */
