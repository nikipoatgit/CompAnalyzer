/*
 * ui.h
 *
 *  Created on: Feb 7, 2026
 *      Author: nikhi
 */
#ifndef UI_H
#define UI_H
#include "main.h"
#include "btn.h"
#include "liquidcrystal_i2c.h"

void initUi(void);
void UiTick(void);
void checkBtnState(void);
void refreshUi(void);
void drawItem(const char *label, uint8_t item);
void disableEditing(void);
void enableEditing(void);
void cycleItem(int8_t direction, uint8_t totalItem);

#define UIREFRESHDELAY 100
#define UIBLINKDELAY 600

typedef struct {
	uint8_t ScreenID;     // enum Screen
	uint8_t cursor;     // menu selection
	uint8_t editing;       // 0 = navigate, 1 = edit value
	uint8_t cursorBlink;
	uint8_t uiRefresh;
} dParams;

typedef struct {
	/* 32-bit */
	uint32_t fFreq;

	/* 16-bit */
	uint16_t vBat;
	uint16_t vCutoffBat;
	uint16_t kBat;
	uint16_t cBat;
	uint16_t dDuty;
	uint16_t iBat;
	uint16_t cCap;
	uint16_t iInd;

	/* 8-bit */
	uint8_t modeBat;
	uint8_t esrCap;
	uint8_t dCap;
} dataValues;

// all Pages Macros
typedef enum {
	SCR_HOME = 0,
	SCR_BAT,
	SCR_CAP,
	SCR_IND,
	SCR_FREQ,
	SCR_BAT_CHARGE,
	SCR_BAT_DISCHARGE_PAGE_0_SET,
	SCR_BAT_DISCHARGE_PAGE_1_SET
}page_t;

//home page
typedef enum {
	SCR_HOME_OPTIONS = 4,
	SCR_HOME_OPTIONS_BAT = 0,
	SCR_HOME_OPTIONS_CAP = 1,
	SCR_HOME_OPTIONS_IND = 2,
	SCR_HOME_OPTIONS_FREQ = 3
}HomeOption_t;

//bat page
typedef enum {
	SCR_BAT_OPTIONS = 2,
	SCR_BAT_OPTIONS_CHARGE = 0,
	SCR_BAT_OPTIONS_DISCHARGE = 1
}BatOption_t;

//bat discharge voltage page
typedef enum {
	SCR_BAT_DISCHARGE_SET_OPTIONS = 5,
	SCR_BAT_DISCHARGE_SET_OPTIONS_PAGECHANGE = 1,
	SCR_BAT_DISCHARGE_SET_OPTIONS_CUTOFF = 0,
	SCR_BAT_DISCHARGE_SET_OPTIONS_MODE = 1,
	SCR_BAT_DISCHARGE_SET_OPTIONS_I = 2,
	SCR_BAT_DISCHARGE_SET_OPTIONS_K = 3,
	SCR_BAT_DISCHARGE_SET_OPTIONS_C = 4
}BatDischargeSetOption_t;

typedef enum {
	SCR_BAT_DISCHARGE_SET_MODE_OPTIONS = 2,
	SCR_BAT_DISCHARGE_SET_MODE_OPTIONS_CC = 0,
	SCR_BAT_DISCHARGE_SET_MODE_OPTIONS_CP = 1
}BatDischargeMode_t;


extern dParams DisplayParams;
extern dataValues DataValues;
extern volatile uint32_t lastPressTick[4];
extern BtnState_t btn[];


#endif
