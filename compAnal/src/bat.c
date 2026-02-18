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
}

void batNavigateItem(int8_t direction) {
	if (DisplayParams.cursor > SCR_BAT_DISCHARGE_SET_OPTIONS_PAGECHANGE) {
		DisplayParams.ScreenID = SCR_BAT_DISCHARGE_PAGE_1_SET;
	} else {
		DisplayParams.ScreenID = SCR_BAT_DISCHARGE_PAGE_0_SET;
	}
	cycleItem(direction, SCR_BAT_DISCHARGE_SET_OPTIONS);
}
// discharge voltage Page related  functions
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

void getVBatAdcValue(char *Voltage) {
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

inline void editBatDischargeParams(int8_t direction, uint16_t *value) {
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

// discharge Current Page related  functions
void setBatDischargePage1(void) {
	setCursor(0, 0);
	writeString("CURR:");
	char string[6];
	getVBatAdcValue(string);
	writeString(string);
	writeString("      ");

	setCursor(2, 0);
	writeString("CI:");
	convertDecimalToString(DataValues.vCutoffBat, string);
	drawItem(string, SCR_BAT_DISCHARGE_SET_OPTIONS_CUTOFF);
	writeString("  ");
	writeString("I:");
	if (DataValues.modeBat == SCR_BAT_DISCHARGE_SET_MODE_OPTIONS_CC) {
		drawItem("CC", SCR_BAT_DISCHARGE_SET_OPTIONS_MODE);
	} else {
		drawItem("CP", SCR_BAT_DISCHARGE_SET_OPTIONS_MODE);
	}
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
	case SCR_BAT_DISCHARGE_SET_OPTIONS_CUTOFF:
		editBatDischargeParams(direction, &DataValues.vCutoffBat);
		break;
	case SCR_BAT_DISCHARGE_SET_OPTIONS_CUTOFF:
		editBatDischargeParams(direction, &DataValues.vCutoffBat);
		break;
	case SCR_BAT_DISCHARGE_SET_OPTIONS_CUTOFF:
		editBatDischargeParams(direction, &DataValues.vCutoffBat);
		break;

	default:
		somethingWentWrong();
		// safety fallback (invalid ScreenID)
		break;
	}
}

