/*
 * utility.h
 *
 *  Created on: Mar 7, 2026
 *      Author: nikhi
 */

#ifndef SRC_UTILITY_H_
#define SRC_UTILITY_H_

#include "main.h"

#define ADCSCALERMULT 330
#define ADCSCALERDIV  4095

extern ADC_HandleTypeDef hadc1;

// converts 6767 to 67.67 string
 void convertDecimalToString(uint16_t value, char *string);
// converts 67674 to 67674 string
 void convertIntegerToString(uint16_t value, char *string);
// converts 4566 to .4566 string
 void convertFloatToString(uint16_t value, char *string);
// converts 4555 to 4.555 string
 void convertFloatToString1(uint16_t value, char *string);

 void getStringVBatAdcValue(char *Voltage);

uint16_t getVbatAdcValue(void);

#endif /* SRC_UTILITY_H_ */
