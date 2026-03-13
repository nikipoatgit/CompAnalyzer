/*
 * bat.c
 *
 *  Created on: Feb 9, 2026
 *      Author: nikhi
 */
#include "bat.h"
#include "utility.h"

TestingParams testingParams = {0};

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

/* 
@brief set the home page of battery also draws arrows on the screen
@params void
@return void
*/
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



void setBatDischargePage0(void) {
	setCursor(0, 0);
	writeString("VBAT:");
	char string[6];
	getStringVBatAdcValue(string);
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
	enableEditing();
//	switch (DisplayParams.cursor) {
//	case SCR_BAT_DISCHARGE_SET_OPTIONS_CUTOFF:
//		enableEditing();
//		break;
//	case SCR_BAT_DISCHARGE_SET_OPTIONS_MODE:
//		enableEditing();
//		break;
//	}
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
		DisplayParams.ScreenID = SCR_BAT;
		DisplayParams.cursor = 0;
	}

}


void setBatDischargePage1(void) {
	setCursor(0, 0);
	writeString("I(ma): ");  // 6 char
	char string[6];
	convertIntegerToString(DataValues.iBat, string);
	drawItem(string, SCR_BAT_DISCHARGE_SET_OPTIONS_I); // 5 + 1 char
	writeString("    "); // 4 char

	setCursor(2, 0);
	writeString("K:"); //2 char
	convertFloatToString1(DataValues.kBat, string);
	drawItem(string, SCR_BAT_DISCHARGE_SET_OPTIONS_K); // 5 char + 1
	writeString("C:");  // 3 char
	convertIntegerToString(DataValues.cBat, string);
	drawItem(string, SCR_BAT_DISCHARGE_SET_OPTIONS_C); // 5 char + 1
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

void setBatDischargeLongBack(void){
	DisplayParams.cursor = SCR_BAT_DISCHARGE_PAGE_0_SET;
}

void setBatDischargeLongOk(void){
	startBatteryDischargeTesting();
}

// TODO string /0 is also counted should be ignored for all use cases
// this is polling/Blocking Function  Battery discharge function
void startBatteryDischargeTesting(void)
{
    testingParams.mah = 0;
    testingParams.iSet = DataValues.iBat;
    testingParams.vCutoffSet = DataValues.vCutoffBat;
    testingParams.power = 0;
    testingParams.time = 0;
    testingParams.testingEnable = SET;

    uint32_t start_tick = HAL_GetTick();
    uint32_t last_tick = start_tick;
    uint32_t page_tick = start_tick;

    uint8_t page = 0;

    uint64_t charge_uC = 0;
    uint64_t time_ms = 0;

    uint32_t hh = 0;
    uint32_t mm = 0;

    HAL_TIM_PWM_Start(PointerToTimerStruct, tim_channel);
    __HAL_TIM_SET_COMPARE(PointerToTimerStruct, tim_channel, 0);

    if (DataValues.modeBat == SCR_BAT_DISCHARGE_SET_MODE_OPTIONS_CC)
    {
        __HAL_TIM_SET_COMPARE(PointerToTimerStruct,
                              tim_channel,
                              convertTo12bit(testingParams.iSet));
    }

    while (testingParams.testingEnable)
    {
        uint32_t now = HAL_GetTick();

    	if (now - last_tick < BATTESTPAGEREFRESHEDELAY) continue ;

        uint32_t dt = now - last_tick;
        last_tick = now;

        checkBatCutoffAndGetBatV();

        if (DataValues.modeBat != SCR_BAT_DISCHARGE_SET_MODE_OPTIONS_CC)
        {
            updatePwmValue();
        }

        /* ---- mAh  ---- */
        // testingParams.iSet in mA
        // dt in ms
        //
        charge_uC += (uint32_t)testingParams.iSet * dt;

        if ( charge_uC > 3600000){
            testingParams.mah++;
            charge_uC -= 3600000;
        }

        /* ---- time calculation ---- */
        time_ms += dt;

        if (time_ms >= 60000)
        {
            mm++;
            time_ms -= 60000;
        }

        if (mm >= 60)
        {
            hh++;
            mm = 0;
        }

        testingParams.time = hh * 100 + mm;

        /* ---- page toggle every 2s ---- */
        if (now - page_tick >= BATTESTPAGETOGGLEDELAY)
        {
            page ^= 1;
            page_tick = now;
        }

        if (page == 0)
            UpdateDisplayDischargingTestPage0();
        else
            UpdateDisplayDischargingTestPage1();

    }

    __HAL_TIM_SET_COMPARE(PointerToTimerStruct, tim_channel, 0);
    HAL_TIM_PWM_Stop(PointerToTimerStruct, tim_channel);

//	TODO : FIX THIS
//    while (1)
//    {
//        if (btn[BTN_BACK].okEvent)
//        {
//            btn[BTN_BACK].okEvent = 0;
//
//            if (btn[BTN_OK].okIsLong)
//            {
//                setBatDischargeLongBack();
//                return;
//            }
//        }
//
//        UpdateDisplayDischargingTestPage0();
//    }
}




void updatePwmValue(void){
	
	uint16_t vBat = checkBatCutoffAndGetBatV();

    if (vBat == 0)
        return;

    testingParams.iSet = (testingParams.power * 1000) / vBat;
	__HAL_TIM_SET_COMPARE(PointerToTimerStruct,tim_channel,convertTo12bit(testingParams.iSet));
}

uint16_t checkBatCutoffAndGetBatV(void){
	uint16_t temp =  getVbatAdcValue();
	if (temp < testingParams.vCutoffSet){
		testingParams.testingEnable = RESET;
	}
	return temp;
}

uint16_t convertTo12bit(uint16_t iBat)
{
    uint32_t temp = ( (uint32_t)DataValues.kBat * (uint32_t)DataValues.iBat )/10000 + DataValues.cBat;

    if (temp > 4095)
        temp = 4095;

    return (uint16_t)temp;
}

void UpdateDisplayDischargingTestPage0(void){
		setCursor(0, 0);
		writeString("mah:");  // 4
		char string[6];
		convertIntegerToString(testingParams.mah, string);
		writeString(string); //5
		writeString("  "); // 2

		convertDecimalToString(testingParams.time,string);
		writeString(string); //5


		setCursor(2, 0);
		writeString("v:"); // 2
		getStringVBatAdcValue(string);
		writeString(string); //5
		writeString(" "); // 1
		writeString("cv:"); // 3
		convertDecimalToString(testingParams.vCutoffSet,string);
		writeString(string);// 5



}
void UpdateDisplayDischargingTestPage1(void){

	setCursor(0, 0);
	writeString("I:");  // 2
	char string[6];
	convertIntegerToString(testingParams.iSet, string);
	writeString(string); //5
	writeString("         "); // 9


	setCursor(2, 0);
	writeString("w:"); // 2
	convertIntegerToString(testingParams.power, string);
	writeString(string); //5
	writeString("         "); // 9
}


