/*
 * ui.c
 *
 *  Created on: Feb 7, 2026
 *      Author: nikhi
 */
#include "main.h"
#include "ui.h"
#include "btn.h"
#include "liquidcrystal_i2c.h"
#include "home.h"
#include "bat.h"
#include "ind.h"
#include "cap.h"

dParams DisplayParams = { 0 };
dataValues DataValues = { 0 };
BtnState_t btn[BTN_COUNT] = {0};


void initUi(void) {
	DataValues.vCutoffBat = 100;
	DataValues.kBat = 1100;
	DataValues.cBat = 1000;
	DataValues.iBat = 12345;


	HAL_Delay(1000);
	setHomePage();
}

void UiTick(void) {
	static uint32_t lastRefresh = 0;
	static uint32_t lastBlink = 0;
	uint32_t now = HAL_GetTick();

	if (now - lastRefresh >= UIREFRESHDELAY) {
		DisplayParams.uiRefresh = 1;
		lastRefresh = now;
	}

	if (now - lastBlink >= UIBLINKDELAY) {
		DisplayParams.cursorBlink ^= 1;
		lastBlink = now;
	}

	if (DisplayParams.uiRefresh) {
		DisplayParams.uiRefresh = 0;
		refreshUi();
	}

	checkBtnState();
}

// this is for blinky arrow or cursor position
void drawItem(const char *label, uint8_t item) {
	writeString(label);

	char ch = ' ';
	if (DisplayParams.cursor == item) {
		if (!DisplayParams.editing || DisplayParams.cursorBlink) {
			ch = '<';
		}
	}

	writeChar(ch);
}

void somethingWentWrong(void) {
	setCursor(0, 0);
	writeString("ERROR !!        ");
	setCursor(2, 0);
	writeString("ERROR !!        ");
}

// cycle home page
void cycleItem(int8_t direction, uint8_t totalItem) {
	DisplayParams.cursor = (DisplayParams.cursor + totalItem + direction)
			% totalItem;
}

// handels + - btn logic
void actionPlusMinusBtn(int8_t direction) {
	switch (DisplayParams.ScreenID) {
	case SCR_HOME:
		cycleItem(direction, SCR_HOME_OPTIONS);
		// draw home screen
		break;

	case SCR_BAT:
		cycleItem(direction, SCR_BAT_OPTIONS);
		// draw battery menu
		break;

	case SCR_BAT_DISCHARGE_PAGE_0_SET:
		if (DisplayParams.editing) {
			batEditParamPlusMinus(direction);
		} else {
			batNavigateItem(direction);
		}
		// draw voltage set screen
		break;

	case SCR_BAT_DISCHARGE_PAGE_1_SET:
		if (DisplayParams.editing) {
			batEditParamPlusMinus(direction);
		} else {
			batNavigateItem(direction);
		}
		// draw voltage set screen
		break;

	case SCR_FREQ:
		// draw frequency screen
		break;

	default:
		somethingWentWrong();
		// safety fallback (invalid ScreenID)
	}
}

void actionOK() {
	switch (DisplayParams.ScreenID) {
	case SCR_HOME:
		setHomeOK();
		// draw home screen
		break;

	case SCR_BAT:
		setBatOK();
		// draw battery menu
		break;

	case SCR_BAT_DISCHARGE_PAGE_0_SET:
		setBatDischargeOK();
		// draw voltage set screen
		break;

	case SCR_BAT_DISCHARGE_PAGE_1_SET:
		setBatDischargeOK();
		// draw current set screen
		break;

	case SCR_FREQ:
		// draw frequency screen
		break;

	default:
		somethingWentWrong();
		// safety fallback (invalid ScreenID)
		break;
	}
}


void actionLongOk() {
	switch (DisplayParams.ScreenID) {
	case SCR_HOME:
		// draw home screen
		break;

	case SCR_BAT:
		// draw battery menu
		break;

	case SCR_BAT_DISCHARGE_PAGE_0_SET:
		setBatDischargeLongOk();
		// draw voltage set screen
		break;

	case SCR_BAT_DISCHARGE_PAGE_1_SET:
		setBatDischargeLongOk();
		// draw current set screen
		break;

	case SCR_FREQ:
		// draw frequency screen
		break;

	default:
		somethingWentWrong();
		// safety fallback (invalid ScreenID)
		break;
	}
}

void actionLongBack() {
	switch (DisplayParams.ScreenID) {
	case SCR_HOME:
		// draw home screen
		break;

	case SCR_BAT:
		// draw battery menu
		break;

	case SCR_BAT_DISCHARGE_PAGE_0_SET:
		setBatDischargeLongBack();
		// draw voltage set screen
		break;

	case SCR_BAT_DISCHARGE_PAGE_1_SET:
		setBatDischargeLongBack();
		// draw current set screen
		break;

	case SCR_FREQ:
		// draw frequency screen
		break;

	default:
		somethingWentWrong();
		// safety fallback (invalid ScreenID)
		break;
	}
}

void actionBack() {
	switch (DisplayParams.ScreenID) {
	case SCR_HOME:
		setHomeBack();
		// draw home screen
		break;

	case SCR_BAT:
		setBatBack();
		// draw battery menu
		break;

	case SCR_BAT_DISCHARGE_PAGE_0_SET:
		setBatDischargeBack();
		// draw voltage set screen
		break;

	case SCR_BAT_DISCHARGE_PAGE_1_SET:
		setBatDischargeBack();
		// draw current set screen
		break;

	case SCR_FREQ:
		// draw frequency screen
		break;

	default:
		somethingWentWrong();
		// safety fallback (invalid ScreenID)
		break;
	}
}

void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
	static uint32_t debounceTick = 0;

    uint32_t now = HAL_GetTick();

    if ( now - debounceTick < DEBOUNCETICK ) return;
    debounceTick = now;

    uint8_t id;

    if (GPIO_Pin == PLUS_Pin) id = BTN_PLUS;
    else if (GPIO_Pin == MINUS_Pin) id = BTN_MINUS;
    else if (GPIO_Pin == OK_Pin) id = BTN_OK;
    else if (GPIO_Pin == BACK_Pin) id = BTN_BACK;
    else return;

    btn[id].pressed = 1;
    btn[id].pressTick = now;
}



//one button can be active
void checkBtnState(void)
{
    uint32_t now = HAL_GetTick();
//    static uint32_t lastRepeatPlus = 0;
//    static uint32_t lastRepeatMinus = 0;

    /* PLUS */
    if (btn[BTN_PLUS].pressed) {
        actionPlusMinusBtn(1);
        btn[BTN_PLUS].pressed = 0;
    }

    /* MINUS */
    if (btn[BTN_MINUS].pressed) {
        actionPlusMinusBtn(-1);
        btn[BTN_MINUS].pressed = 0;
    }

    /* OK */
    if (btn[BTN_OK].pressed) {
    	if (BTN_OK_READ()){
    		if (now - btn[BTN_OK].pressTick > LONG_PRESS_MS){
    			actionLongOk();
    			btn[BTN_OK].pressed = 0;
    		}
    	}
    	else {
			actionOK();
			btn[BTN_OK].pressed = 0;
    	}
    }

    /* BACK */
    if (btn[BTN_BACK].pressed) {
        actionBack();
        btn[BTN_BACK].pressed = 0;
    }
}

void refreshUi(void) {
	switch (DisplayParams.ScreenID) {
	case SCR_HOME:
		setHomePage();
		// draw home screen
		break;
	case SCR_BAT:
		setBatHomePage();
		// draw battery menu
		break;

	case SCR_BAT_DISCHARGE_PAGE_0_SET:
		setBatDischargePage0();
		// draw voltage set screen
		break;

	case SCR_BAT_DISCHARGE_PAGE_1_SET:
		setBatDischargePage1();
		// draw current set screen
		break;

	case SCR_BAT_CHARGE:

		// draw current set screen
		break;
	case SCR_IND:
		// draw frequency screen
		break;
	case SCR_FREQ:
		// draw frequency screen
		break;

	default:
		somethingWentWrong();
		// safety fallback (invalid ScreenID)
		break;
	}
}

void enableEditing(void) {
	DisplayParams.editing = 1;
}
void disableEditing(void) {
	DisplayParams.editing = 0;
}

