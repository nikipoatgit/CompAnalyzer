/*
 * bat.h
 *
 *  Created on: Feb 9, 2026
 *      Author: nikhi
 */

#ifndef INC_BAT_H_
#define INC_BAT_H_

#include "ui.h"
#include "main.h"
#include "liquidcrystal_i2c.h"

extern ADC_HandleTypeDef hadc1;
extern dataValues DataValues;

#define ADCSCALERMULT 330
#define ADCSCALERDIV  4095

void setBatOK(void);
void setBatHomePage(void);
void setBatBack(void);

void setBatDischargeOK(void);
void setBatDischargeVoltageHomePage(void);
void editBatDischargeCutoffVoltage(int8_t direction);
void editBatDischargeMode(void);
void setBatDischargeBack(void);

void batNavigateItem(int8_t direction);

void setBatDischargeCurrentHomePage(void);


#endif /* INC_BAT_H_ */
