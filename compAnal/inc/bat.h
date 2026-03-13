/*
 * bat.h
 *
 *  Created on: Feb 9, 2026
 *      Author: nikhi
 */

#ifndef INC_BAT_H_
#define INC_BAT_H_

#include "ui.h"
#include "btn.h"
#include "home.h"
#include "main.h"
#include "liquidcrystal_i2c.h"
#include "utility.h"

extern ADC_HandleTypeDef hadc1;
extern dataValues DataValues;
extern TIM_HandleTypeDef * PointerToTimerStruct;

#define tim_channel TIM_CHANNEL_1
#define BATTESTPAGETOGGLEDELAY 5000
#define BATTESTPAGEREFRESHEDELAY 500


typedef struct {
	uint32_t mah;
	uint16_t iSet;
	uint16_t vCutoffSet;
	uint16_t power;
	uint16_t time;
	uint8_t dFlag;
	uint8_t testingEnable;
}TestingParams;


void setBatOK(void);
void setBatHomePage(void);
void setBatBack(void);


void setBatDischargePage0(void);
void setBatDischargePage1(void);
void setBatDischargeBack(void);
void setBatDischargeOK(void);

void batEditParamPlusMinus(int8_t direction);
void batNavigateItem(int8_t direction);
void setBatDischargeLongBack(void);
void startBatteryDischargeTesting(void);
uint16_t checkBatCutoffAndGetBatV(void);
uint16_t convertTo12bit(uint16_t iBat);
void UpdateDisplayDischargingTestPage0(void);
void UpdateDisplayDischargingTestPage1(void);
void updatePwmValue(void);
void setBatDischargeLongOk(void);
#endif /* INC_BAT_H_ */
