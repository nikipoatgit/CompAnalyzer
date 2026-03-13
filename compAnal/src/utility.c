/*
 * utility.c
 *
 *  Created on: Mar 7, 2026
 *      Author: nikhi
 */

#include "utility.h"


/*
@brief convert decimal number into a string eg 6767 -> 67.67
@params uint16_t value , amy digit after 4th place is discarded 
@params char *string , puts 5 char is above accordang to the number of digits
@return void
*/
 void convertDecimalToString(uint16_t value, char *string) {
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


/*
@brief convert decimal number into a string eg 67674 -> 67674
@params uint16_t value , amy digit after 5th place is discarded 
@params char *string , puts 5 char is above accordang to the number of digits
@return void
*/
 void convertIntegerToString(uint16_t value, char *string) {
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

/*
@brief convert decimal number into a string eg 7674 -> .7674
@params uint16_t value , amy digit after 4th place is discarded 
@params char *string , puts 5 char is above accordang to the number of digits
@return void
*/
 void convertFloatToString(uint16_t value, char *string) {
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


 /*
 @brief convert decimal number into a string eg 7674 -> 7.674
 @params uint16_t value , amy digit after 4th place is discarded
 @params char *string , puts 5 char is above accordang to the number of digits
 @return void
 */
 void convertFloatToString1(uint16_t value, char *string) {
 	string[5] = '\0';
 	string[4] = (value % 10) + '0';
 	value = value / 10;
 	string[3] = (value % 10) + '0';
 	value = value / 10;
 	string[2] = (value % 10) + '0';
 	string[1] = '.';
 	value = value / 10;
 	string[0] = (value % 10) + '0';

 }

/*
@brief convert decimal number into a string eg TODO
@params uint16_t value , any digit after 4th place is discarded 
@params char *string , puts 5 char is above accordang to the number of digits
@return void
*/
 void convertTimeToString(uint16_t value, char *string) {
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

/*

@brief convert decimal number into a string eg 1262 -> 12.62
@params char * Volatge  
*/
 void getStringVBatAdcValue(char *Voltage) {
	uint32_t adcValue = 0x00;
	if (HAL_ADC_Start(&hadc1) == HAL_OK) {
		HAL_ADC_PollForConversion(&hadc1, HAL_MAX_DELAY);
		adcValue = HAL_ADC_GetValue(&hadc1);
		HAL_ADC_Stop(&hadc1);
	}
	uint16_t vBat = (adcValue * ADCSCALERMULT) / ADCSCALERDIV;
	convertDecimalToString(vBat, Voltage);
}

/*
@brief returns bat voltage in this format 1226  == 12.26v
@params void
*/
 uint16_t getVbatAdcValue() {
	uint32_t adcValue = 0x00;
	if (HAL_ADC_Start(&hadc1) == HAL_OK) {
		HAL_ADC_PollForConversion(&hadc1, HAL_MAX_DELAY);
		adcValue = HAL_ADC_GetValue(&hadc1);
		HAL_ADC_Stop(&hadc1);
	}
	return  (adcValue * ADCSCALERMULT) / ADCSCALERDIV;
}
