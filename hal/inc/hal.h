/*
 * hal.h - hardware abstraction layer of CompAnalyzer
 *
 * This is the ONLY interface between the portable code (compAnal/,
 * LiquidCrystal/) and a microcontroller. To support a new MCU, implement
 * every function below in ports/<mcu>/ and leave the portable code alone.
 *
 * Rules for a port
 *  - Every function returns in bounded time. Nothing may wait forever.
 *  - Functions are called from the main loop only, never from an interrupt,
 *    except hal_emergency_off() which must be callable from anywhere.
 *  - A feature the board does not have returns HAL_STATUS_UNSUPPORTED; the UI
 *    then shows "NOT AVAILABLE" for that instrument.
 *
 * Naming: lower-case hal_* / HAL_STATUS_* is ours, HAL_Xxx() belongs to ST.
 */
#ifndef HAL_H_
#define HAL_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
	HAL_STATUS_OK = 0,
	HAL_STATUS_ERROR,
	HAL_STATUS_TIMEOUT,
	HAL_STATUS_UNSUPPORTED
} hal_status_t;

/* ---- system ------------------------------------------------------------- */

/* Bring up everything below and start the watchdog. On return load and charger
 * are off. */
hal_status_t hal_init(void);

/* Free-running counters, both wrap at 2^32. Always compare by subtraction. */
uint32_t hal_millis(void);
uint32_t hal_micros(void);
void hal_delay_ms(uint32_t ms);

/* Must be called at least every HAL_WATCHDOG_MIN_MS or the MCU resets. */
#define HAL_WATCHDOG_MIN_MS 1000u
void hal_watchdog_kick(void);

/* ---- buttons ------------------------------------------------------------ */

typedef enum {
	HAL_BUTTON_PLUS = 0,
	HAL_BUTTON_MINUS,
	HAL_BUTTON_OK,
	HAL_BUTTON_BACK,
	HAL_BUTTON_COUNT
} hal_button_t;

/* Raw, un-debounced level. true = physically pressed. */
bool hal_button_is_pressed(hal_button_t button);

/* ---- ADC ---------------------------------------------------------------- */

typedef enum {
	HAL_ADC_BATTERY = 0, /* battery voltage, after any divider */
	HAL_ADC_CAP,         /* voltage of the capacitor under test */
	HAL_ADC_TEMPERATURE, /* NTC on the battery, to GND with a pull-up */
	HAL_ADC_COUNT
} hal_adc_channel_t;

/* Ports with another resolution must scale their result to 0..4095. */
#define HAL_ADC_FULL_SCALE 4095u

/* One blocking conversion (well below 1 ms). *raw is untouched on failure. */
hal_status_t hal_adc_read(hal_adc_channel_t channel, uint16_t *raw);

/* Measured voltage that corresponds to HAL_ADC_FULL_SCALE. UNSUPPORTED if the
 * MCU cannot measure it: BAT_ADC_VREF_MV is used instead, and charging is
 * refused unless the board defines that value itself. */
hal_status_t hal_adc_vref_mv(uint32_t *mv);

/* ---- electronic load reference (PWM -> RC filter -> current sink) -------- */

#define HAL_LOAD_DUTY_MAX 4095u

/* 0 = no current. The pin must be actively driven low at 0, never floating. */
hal_status_t hal_load_set_duty(uint16_t duty);

/* ---- charger reference (PWM -> RC filter -> current source) and enable ---- */

/* Same scale as the load. 0 also disables the current source; anything else
 * enables it. The caller keeps the load off while charging. */
hal_status_t hal_charger_set_duty(uint16_t duty);

/* Load and charger off, until the next reset. Safe from any context, including
 * fault handlers and before hal_init(). */
void hal_emergency_off(void);

/* ---- display bus --------------------------------------------------------- */

/* Blocking write, addr is the 7-bit address. */
hal_status_t hal_i2c_write(uint8_t addr, const uint8_t *data, size_t len);

/* ---- frequency input ----------------------------------------------------- */

typedef enum {
	HAL_FREQ_COUNT = 0, /* count edges in hardware, for high frequencies */
	HAL_FREQ_PERIOD     /* timestamp edges, for low frequencies */
} hal_freq_mode_t;

typedef struct {
	uint32_t periods; /* number of complete input periods... */
	uint32_t ticks;   /* ...and the time they took... */
	uint32_t tick_hz; /* ...in ticks of this frequency */
	bool overrun;     /* PERIOD mode missed edges: input too fast for it */
} hal_freq_sample_t;

hal_status_t hal_freq_start(hal_freq_mode_t mode);
/* An input too fast for PERIOD mode may be reported as overrun, as no periods or
 * as a wrong value: the caller always looks with COUNT mode first. */
/* Ends the measurement started by hal_freq_start() and returns its result. */
hal_status_t hal_freq_stop(hal_freq_sample_t *sample);

/* ---- capacitance front end ----------------------------------------------- */

typedef enum {
	HAL_CAP_OFF = 0,     /* all drive pins inactive */
	HAL_CAP_DISCHARGE,   /* pull the capacitor to GND through the low resistor */
	HAL_CAP_CHARGE_LOW,  /* charge to ADC full scale through the low resistor */
	HAL_CAP_CHARGE_HIGH, /* charge to ADC full scale through the high resistor */
	HAL_CAP_PULSE        /* same through the pulse resistor, for ESR */
} hal_cap_drive_t;

hal_status_t hal_cap_drive(hal_cap_drive_t drive);

#endif /* HAL_H_ */
