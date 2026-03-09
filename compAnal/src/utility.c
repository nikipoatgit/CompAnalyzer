/*
 * utility.c
 *
 *  Created on: Mar 7, 2026
 *      Author: nikhi
 */

#include "utility.h"

// converts 6767 to 67.67 string
static void convertDecimalToString(uint16_t value, char *string) {
	string[5] = '\0';
	string[4] = (value % 10) + '0';
	value = value / 10;
	string[3] = (value % 10) + '0';
	value = value / 10;
	string[2] = '.';
	string[1] = (value % 10) + '0';
	value = value / 10;
	string[0] = (value % 10) + '0';
}

// converts 67674 to 67674 string
static void convertIntegerToString(uint16_t value, char *string) {
	string[5] = '\0';
	string[4] = (value % 10) + '0';
	value = value / 10;
	string[3] = (value % 10) + '0';
	value = value / 10;
	string[2] = (value % 10) + '0';
	value = value / 10;
	string[1] = (value % 10) + '0';
	value = value / 10;
	string[0] = (value % 10) + '0';
}

// converts 4566 to .4566 string
static void convertFloatToString(uint16_t value, char *string) {
	string[5] = '\0';
	string[4] = (value % 10) + '0';
	value = value / 10;
	string[3] = (value % 10) + '0';
	value = value / 10;
	string[2] = (value % 10) + '0';
	value = value / 10;
	string[1] = (value % 10) + '0';
	string[0] = '.';
}

//
static void convertTimeToString(uint16_t value, char *string) {
	string[5] = '\0';
	string[4] = (value % 10) + '0';
	value = value / 10;
	string[3] = (value % 10) + '0';
	value = value / 10;
	string[2] = (value % 10) + '0';
	value = value / 10;
	string[1] = (value % 10) + '0';
	string[0] = '.';
}

static void getStringVBatAdcValue(char *Voltage) {
	uint32_t adcValue = 0x00;
	if (HAL_ADC_Start(&hadc1) == HAL_OK) {
		HAL_ADC_PollForConversion(&hadc1, HAL_MAX_DELAY);
		adcValue = HAL_ADC_GetValue(&hadc1);
		HAL_ADC_Stop(&hadc1);
	}
	uint16_t vBat = (adcValue * ADCSCALERMULT) / ADCSCALERDIV;
	convertDecimalToString(vBat, Voltage);
}

static uint16_t getVbatAdcValue() {
	uint32_t adcValue = 0x00;
	if (HAL_ADC_Start(&hadc1) == HAL_OK) {
		HAL_ADC_PollForConversion(&hadc1, HAL_MAX_DELAY);
		adcValue = HAL_ADC_GetValue(&hadc1);
		HAL_ADC_Stop(&hadc1);
	}
	return  (adcValue * ADCSCALERMULT) / ADCSCALERDIV;
}
