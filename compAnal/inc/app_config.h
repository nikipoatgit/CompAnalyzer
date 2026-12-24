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
/* CIRCUIT: ADC reference, and battery divider V_battery = V_pin * NUM / DEN.
 * 2/1 = 100k from battery to pin and 100k from pin to GND: 0..6.60 V.
 * Without a divider use 1/1 and NEVER connect more than 3.30 V. */
#define BAT_ADC_VREF_MV 3300u
#define BAT_DIVIDER_NUM 2u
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

/* ---- charger (one lithium cell) ---- */
#define CHG_K 20475u /* CIRCUIT: duty = K * I[mA] / 10000 + C, 2 A full scale */
#define CHG_C 0u     /* CIRCUIT */
#define CHG_I_MIN_MA 50u
#define CHG_I_MAX_MA 2000u /* CIRCUIT: rating of the current source */
#define CHG_TARGET_MIN_CV 350u
#define CHG_TARGET_MAX_CV 435u
#define CHG_HOURS_MAX 24u
#define CHG_DEFAULT_TARGET_CV 420u /* Li-ion 4.20 V; LiFePO4 needs 3.65 V */
#define CHG_DEFAULT_I_MA 500u
#define CHG_DEFAULT_HOURS 5u

#define CHG_CELL_MIN_MV 2000u /* below: no cell, or not safe to revive */
#define CHG_PRECHARGE_MV 3000u
#define CHG_PRECHARGE_DIVISOR 10u
#define CHG_PRECHARGE_MAX_MS 1800000u
#define CHG_CV_BAND_MV 5u
#define CHG_OVERVOLTAGE_MV 100u
#define CHG_TAPER_DIVISOR 10u /* finished below set current / 10... */
#define CHG_TAPER_MS 30000u   /* ...for this long */
#define CHG_BAD_SAMPLES 3u
#define CHG_TEMP_MIN_DC 0     /* 0.1 degC */
#define CHG_TEMP_MAX_DC 450

/* ---- battery temperature sensor ---- */
#define NTC_OHM_AT_25C 10000.0f /* CIRCUIT */
#define NTC_BETA 3950.0f        /* CIRCUIT */
#define NTC_PULLUP_OHM 10000.0f /* CIRCUIT */
#define NTC_SHORT_RAW 100u      /* hotter than about 120 degC */
#define NTC_OPEN_RAW 3950u      /* colder than about -35 degC */
#define BAT_TEMP_MAX_DC 600     /* ends a discharge test, if a sensor exists */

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

/* ESR: the voltage step when a current is switched on through this resistor */
#define CAP_R_PULSE_OHM 47.0f    /* CIRCUIT: including the switch */
#define CAP_ESR_MIN_PF 47.0e6f   /* smaller parts charge too fast */
#define CAP_ESR_PULSES 16u
#define CAP_DISSIPATION_HZ 120.0f /* usual test frequency of electrolytics */

/* ---- inductance ---- */
#define IND_REF_CAP_PF 1000.0f /* CIRCUIT: capacitor of the LC oscillator */
#define IND_MIN_HZ 1000u       /* below this the oscillator is not running */

#endif /* APP_CONFIG_H_ */
