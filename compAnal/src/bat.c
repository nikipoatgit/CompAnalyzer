/*
 * bat.c
 *
 *  Created on: Feb 9, 2026
 *      Author: nikhi
 */
#include "bat.h"

// bat home page related functions
void setBatOK(void) {
	switch (DisplayParams.cursor) {
	case SCR_BAT_OPTIONS_CHARGE:
		DisplayParams.ScreenID = SCR_BAT_CHARGE; // charging home page
		break;
	case SCR_BAT_OPTIONS_DISCHARGE:
		DisplayParams.ScreenID = SCR_BAT_DISCHARGE_PAGE_0_SET; // discharging home page
		break;
	}
	DisplayParams.cursor = 0;
}

void setBatHomePage(void) {
	setCursor(0, 0);
	drawItem("Charging", SCR_BAT_OPTIONS_CHARGE);
	writeString("       ");

	setCursor(2, 0);
	drawItem("Discharging", SCR_BAT_OPTIONS_DISCHARGE);
	writeString("    ");
}

void setBatBack(void) {
	setHomeOK();
}

void batNavigateItem(int8_t direction) {
	cycleItem(direction, SCR_BAT_DISCHARGE_SET_OPTIONS);
	if (DisplayParams.cursor > SCR_BAT_DISCHARGE_SET_OPTIONS_PAGECHANGE) {
		DisplayParams.ScreenID = SCR_BAT_DISCHARGE_PAGE_1_SET;
	} else {
		DisplayParams.ScreenID = SCR_BAT_DISCHARGE_PAGE_0_SET;
	}
}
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

static void getVBatAdcValue(char *Voltage) {
	uint32_t adcValue = 0x00;
	if (HAL_ADC_Start(&hadc1) == HAL_OK) {
		HAL_ADC_PollForConversion(&hadc1, HAL_MAX_DELAY);
		adcValue = HAL_ADC_GetValue(&hadc1);
		HAL_ADC_Stop(&hadc1);
	}
	uint16_t vBat = (adcValue * ADCSCALERMULT) / ADCSCALERDIV;
	convertDecimalToString(vBat, Voltage);
}

void setBatDischargePage0(void) {
	setCursor(0, 0);
	writeString("VBAT:");
	char string[6];
	getVBatAdcValue(string);
	writeString(string);
	writeString("      ");

	setCursor(2, 0);
	writeString("CV:");
	convertDecimalToString(DataValues.vCutoffBat, string);
	drawItem(string, SCR_BAT_DISCHARGE_SET_OPTIONS_CUTOFF);
	writeString("  ");
	writeString("M:");
	if (DataValues.modeBat == SCR_BAT_DISCHARGE_SET_MODE_OPTIONS_CC) {
		drawItem("CC", SCR_BAT_DISCHARGE_SET_OPTIONS_MODE);
	} else {
		drawItem("CP", SCR_BAT_DISCHARGE_SET_OPTIONS_MODE);
	}
}

void setBatDischargeOK(void) {
	switch (DisplayParams.cursor) {
	case SCR_BAT_DISCHARGE_SET_OPTIONS_CUTOFF:
		enableEditing();
		break;
	case SCR_BAT_DISCHARGE_SET_OPTIONS_MODE:
		enableEditing();
		break;
	}
}

static inline void editBatDischargeParams(int8_t direction, uint16_t *value) {
	*value += direction;
}

static inline void editBatDischargeMode() {
	if (DataValues.modeBat == SCR_BAT_DISCHARGE_SET_MODE_OPTIONS_CC) {
		DataValues.modeBat = SCR_BAT_DISCHARGE_SET_MODE_OPTIONS_CP;
	} else {
		DataValues.modeBat = SCR_BAT_DISCHARGE_SET_MODE_OPTIONS_CC;
	}
}

void setBatDischargeBack(void) {
	if (DisplayParams.editing == 1) {
		disableEditing();
	} else {
		DisplayParams.cursor = SCR_BAT;
	}

}


void setBatDischargePage1(void) {
	setCursor(0, 0);
	writeString("I(ma): ");  // 6 char
	char string[6];
	convertDecimalToString(DataValues.iBat, string);
	drawItem(string, SCR_BAT_DISCHARGE_SET_OPTIONS_I); //7 char
	writeString("   "); // 2 char

	setCursor(2, 0);
	writeChar('K'); //1 char
	convertFloatToString(DataValues.kBat, string);
	drawItem(string, SCR_BAT_DISCHARGE_SET_OPTIONS_K); // 7 char
	writeChar('C'); // 1 char
	convertFloatToString(DataValues.cBat, string);
	drawItem(string, SCR_BAT_DISCHARGE_SET_OPTIONS_C); // 7 char
}

//determine which params will be edited
void batEditParamPlusMinus(int8_t direction) {
	switch (DisplayParams.cursor) {
	case SCR_BAT_DISCHARGE_SET_OPTIONS_CUTOFF:
		editBatDischargeParams(direction, &DataValues.vCutoffBat);
		break;
	case SCR_BAT_DISCHARGE_SET_OPTIONS_MODE:
		editBatDischargeMode();
		break;
	case SCR_BAT_DISCHARGE_SET_OPTIONS_I:
		editBatDischargeParams(direction, &DataValues.iBat);
		break;
	case SCR_BAT_DISCHARGE_SET_OPTIONS_K:
		editBatDischargeParams(direction, &DataValues.kBat);
		break;
	case SCR_BAT_DISCHARGE_SET_OPTIONS_C:
		editBatDischargeParams(direction, &DataValues.cBat);
		break;
	}
}

