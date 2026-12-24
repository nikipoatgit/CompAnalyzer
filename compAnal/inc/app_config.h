/*
 * app_config.h - every tunable of the application in one place.
 * Values that depend on the analog circuit are marked CIRCUIT: check them
 * against the real board before trusting a reading.
 */
#ifndef APP_CONFIG_H_
#define APP_CONFIG_H_

/* ---- UI ---- */
#define UI_DRAW_PERIOD_MS 100u
#define UI_BLINK_PERIOD_MS 600u
#define UI_SPLASH_MS 1000u

/* ---- buttons ---- */
#define BTN_DEBOUNCE_MS 20u
#define BTN_LONG_PRESS_MS 2000u
#define BTN_REPEAT_START_MS 1000u
#define BTN_REPEAT_MS 100u

/* ---- display ---- */
#define LCD_I2C_ADDR 0x20u /* CIRCUIT: PCF8574 0x20-0x27, PCF8574A 0x38-0x3F */

/* ---- battery ---- */
/* CIRCUIT: ADC reference in 10 mV units, and battery divider ratio
 * V_battery = V_pin * NUM / DEN. 1/1 means the battery goes straight to the
 * pin, so nothing above 3.30 V may be connected. */
#define BAT_ADC_VREF_CV 330u
#define BAT_DIVIDER_NUM 1u
#define BAT_DIVIDER_DEN 1u

#define BAT_I_MAX_MA 20000u  /* CIRCUIT: rating of the current sink */
#define BAT_P_MAX_MW 60000u  /* CIRCUIT: rating of the current sink */
#define BAT_CUTOFF_MIN_CV 50u
#define BAT_CUTOFF_MAX_CV 9999u

#define BAT_DEFAULT_CUTOFF_CV 300u /* 3.00 V */
#define BAT_DEFAULT_I_MA 500u
#define BAT_DEFAULT_P_MW 1000u
#define BAT_DEFAULT_K 1100u /* CIRCUIT: duty = K * I[mA] / 10000 + C */
#define BAT_DEFAULT_C 1000u /* CIRCUIT */

#define BAT_SAMPLE_PERIOD_MS 100u
#define BAT_ADC_AVERAGE 8u
#define BAT_CUTOFF_SAMPLES 3u /* consecutive low samples that end a test */
#define BAT_ADC_FAIL_LIMIT 3u /* consecutive ADC errors that end a test */
#define BAT_PAGE_TOGGLE_MS 5000u

/* ---- frequency ---- */
#define FREQ_COUNT_GATE_MS 500u
#define FREQ_PERIOD_GATE_MS 2000u
#define FREQ_PERIOD_BELOW_HZ 5000u  /* COUNT -> PERIOD below this */
#define FREQ_COUNT_ABOVE_HZ 10000u  /* PERIOD -> COUNT above this */

/* ---- capacitance ---- */
#define CAP_R_LOW_OHM 1000.0f     /* CIRCUIT */
#define CAP_R_HIGH_OHM 1000000.0f /* CIRCUIT */
#define CAP_DISCHARGED_RAW 40u    /* about 1 % of full scale */
#define CAP_TARGET_RAW 2048u      /* evaluate at about half charge */
#define CAP_SATURATED_RAW 4000u    /* too close to full charge to evaluate */
#define CAP_MIN_LOW_US 200u       /* faster than this: use the high resistor */
#define CAP_MAX_HIGH_US 500000u   /* slower than this: use the low resistor */
#define CAP_BURST_US 5000u        /* longest busy-wait inside one tick */
#define CAP_DISCHARGE_TIMEOUT_MS 15000u
#define CAP_CHARGE_TIMEOUT_MS 10000u
#define CAP_PAUSE_MS 200u
#define CAP_ZERO_MAX_PF 1000.0f   /* largest stray capacitance OK may zero */

/* ---- inductance ---- */
#define IND_REF_CAP_PF 1000.0f /* CIRCUIT: capacitor of the LC oscillator */
#define IND_MIN_HZ 1000u       /* below this the oscillator is not running */

#endif /* APP_CONFIG_H_ */
