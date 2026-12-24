/*
 * hal_host.h - control panel of the simulated board
 *
 * hal_host.c implements hal.h on a PC. This header is what tests and the
 * terminal simulator use to press buttons, connect parts and break things.
 *
 * Simulated time only moves when something takes time: hal_delay_ms(), an ADC
 * conversion, an I2C byte, or host_advance_*(). It never follows the PC clock.
 */
#ifndef HAL_HOST_H_
#define HAL_HOST_H_

#include <stdbool.h>
#include <stdint.h>
#include "hal.h"

#define HOST_ADC_US 25u
#define HOST_ADC_TIMEOUT_US 2000u
#define HOST_I2C_BYTE_US 90u
#define HOST_I2C_TIMEOUT_US 20000u
#define HOST_FOREVER UINT32_MAX /* as a failure count */

/* ---- reset and time ------------------------------------------------------ */

/* Everything back to power-up: nothing pressed or injected, battery fixed at
 * 3.20 V, no capacitor, no signal, LCD present, time 0. The static variables
 * of the application are NOT reset (test.h runs each test in a new process). */
void host_reset(void);
/* The same, but with the clock starting elsewhere, to test counter wrap. */
void host_reset_at(uint64_t start_us);
uint64_t host_now_us(void);
void host_advance_us(uint64_t us);
void host_advance_ms(uint32_t ms);

/* ---- buttons ------------------------------------------------------------- */

void host_button_set(hal_button_t button, bool pressed);

/* ---- battery and electronic load ----------------------------------------- */

typedef struct {
	double full_mv;       /* open-circuit voltage when full... */
	double empty_mv;      /* ...falling linearly to this, then 20x faster */
	double capacity_mah;
	double resistance_mohm;
	double k, c;          /* true circuit: I[mA] = (duty - c) * 10000 / k */
} host_battery_t;

/* Fixed ADC reading, whatever the load does. */
void host_battery_set_raw(uint16_t raw);
/* The same in millivolt at the battery terminals. */
void host_battery_set_mv(double mv);
/* A battery that reacts to the load. Starts full. */
void host_battery_set_model(const host_battery_t *battery);
/* Model with typical values and the k / c defaults of app_config.h. */
host_battery_t host_battery_default(void);
double host_battery_mv(void);        /* terminal voltage now */
double host_battery_drawn_mah(void); /* true charge taken since it was set */

uint16_t host_load_duty(void);       /* last duty accepted by the port */
uint16_t host_load_max_duty(void);   /* highest one since the reset */
bool host_load_emergency(void);      /* pin latched low until hal_init() */
double host_load_current_ma(void);   /* true current, battery model only */

/* The charger pushes (duty - CHG_C) * 10000 / CHG_K mA into the battery model.
 * With an open cell the voltage rises to HOST_CHARGER_OPEN_MV while it is on. */
#define HOST_CHARGER_OPEN_MV 5000.0
uint16_t host_charger_duty(void);
uint16_t host_charger_max_duty(void);
double host_charger_current_ma(void);
void host_charger_fail(uint32_t count); /* like host_load_fail() */
void host_battery_set_connected(bool connected);
/* Were load and charger ever on together? */
bool host_was_shoot_through(void);

/* Battery temperature; NAN = no sensor. Default 25 degC. */
void host_temperature_set(double celsius);
/* True ADC reference, and whether the port can measure it. Default 3000 mV. */
void host_vref_set(double mv, hal_status_t measurable);
/* The next count calls of hal_load_set_duty() fail and leave the duty as it
 * was: the worst case, an output that is stuck on. */
void host_load_fail(uint32_t count);

/* ---- failures ------------------------------------------------------------ */

/* status: HAL_STATUS_ERROR, or HAL_STATUS_TIMEOUT which also costs time. */
void host_adc_fail(hal_adc_channel_t channel, hal_status_t status,
		uint32_t count);
/* HAL_STATUS_ERROR is a NACK of the address: no byte reaches the display. */
void host_i2c_fail(hal_status_t status, uint32_t count);
/* The next write breaks off after this many data bytes. */
void host_i2c_fail_after_bytes(uint32_t bytes);
void host_init_fail(hal_status_t status); /* HAL_STATUS_OK to undo */

typedef enum {
	HOST_FEATURE_ADC_BATTERY = 0,
	HOST_FEATURE_ADC_CAP,
	HOST_FEATURE_LOAD,
	HOST_FEATURE_CHARGER,
	HOST_FEATURE_FREQ_COUNT,
	HOST_FEATURE_FREQ_PERIOD,
	HOST_FEATURE_CAP_DRIVE,
	HOST_FEATURE_COUNT
} host_feature_t;

/* Make the functions of a feature return HAL_STATUS_UNSUPPORTED. */
void host_set_unsupported(host_feature_t feature, bool unsupported);

/* ---- display ------------------------------------------------------------- */

/* Unplug it, or plug it in again (which powers it up afresh). The content is
 * read through lcd_emulator.h. */
void host_lcd_set_present(bool present);
void host_lcd_set_address(uint8_t addr);

/* ---- capacitor under test ------------------------------------------------ */

void host_cap_set_pf(double pf);        /* 0 = nothing connected */
void host_cap_set_stray_pf(double pf);  /* always in parallel, default 0 */
void host_cap_set_leak_ohm(double ohm); /* to GND, 0 = no leakage */
void host_cap_set_short(bool shorted);
void host_cap_set_esr_ohm(double ohm);
void host_cap_set_voltage(double fraction); /* present charge, 1 = supply */
void host_cap_hold_raw(int raw);        /* force the node, -1 = release */
double host_cap_voltage(void);
hal_cap_drive_t host_cap_drive_state(void);

/* ---- frequency input ----------------------------------------------------- */

#define HOST_FREQ_MAX_EDGES 30000u     /* PERIOD mode, as in the STM32 port */
#define HOST_FREQ_TIMER_HZ 84000000u
#define HOST_FREQ_FILTER_HZ 164062.5   /* 50 % duty through a 3.05 us filter */
#define HOST_FREQ_OVERRUN_HZ 1000000.0

void host_freq_set_hz(double hz); /* 0 = no signal; may change at any time */
/* PERIOD mode sees no edge at all above filter_hz (the digital input filter
 * of the STM32 port) and reports an overrun above overrun_hz. 0 disables. */
void host_freq_set_period_limits(double filter_hz, double overrun_hz);
bool host_freq_running(void);

/* ---- watchdog ------------------------------------------------------------ */

bool host_watchdog_started(void);
/* Longest time without a kick since hal_init(), including the time since the
 * last one. Must stay below HAL_WATCHDOG_MIN_MS * 1000. */
uint64_t host_watchdog_longest_us(void);
void host_watchdog_restart_tracking(void);

#endif /* HAL_HOST_H_ */
