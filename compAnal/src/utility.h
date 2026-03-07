/*
 * utility.h
 *
 *  Created on: Mar 7, 2026
 *      Author: nikhi
 */

#ifndef SRC_UTILITY_H_
#define SRC_UTILITY_H_

#include "main.h"

// converts 6767 to 67.67 string
static void convertDecimalToString(uint16_t value, char *string);
// converts 67674 to 67674 string
static void convertIntegerToString(uint16_t value, char *string);
// converts 4566 to .4566 string
static void convertFloatToString(uint16_t value, char *string);

static void getVBatAdcValue(char *Voltage);
#endif /* SRC_UTILITY_H_ */
