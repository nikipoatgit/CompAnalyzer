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
BtnState_t btn[BTN_COUNT];

void initUi(void) {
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
	case SCR_FREQ:
		// draw frequency screen
		break;

	default:
		somethingWentWrong();
		// safety fallback (invalid ScreenID)
		break;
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

void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin) {
	static uint32_t last_btn_IT = 0;
	uint32_t now = HAL_GetTick();

	/*
	 * was hardware DEBOUNCING is expected
	 */
//	if (now - last_btn_IT < DEBOUNCE_MS)
//		return;

	last_btn_IT = now;

	uint8_t id;
	uint8_t state;

	if (GPIO_Pin == PLUS_Pin) {
		id = BTN_PLUS;
		state = BTN_PLUS_READ();     // 1 = pressed or currently reset
	} else if (GPIO_Pin == MINUS_Pin) {
		id = BTN_MINUS;
		state = BTN_MINUS_READ();
	} else if (GPIO_Pin == OK_Pin) {
		id = BTN_OK;
		state = BTN_OK_READ();
	} else if (GPIO_Pin == BACK_Pin) {
		id = BTN_BACK;
		state = BTN_BACK_READ();
	} else {
		return;
	}

	/* PRESS (falling edge) */
	if (state && !btn[id].pressed) {
		btn[id].pressed = 1;
		btn[id].pressTick = now;
		if (id == BTN_PLUS || id == BTN_MINUS) {
			btn[id].okEvent  = 1;
		}
	}

	/* RELEASE (rising edge) */
	else if (!state && btn[id].pressed) {
		// TODO : can be optimize with less than
	    if (id == BTN_OK || id == BTN_BACK) {
	        uint32_t held = now - btn[id].pressTick;
	        btn[id].okIsLong = (held >= OK_LONG_MS);
	        btn[id].okEvent  = 1;
	    }
	    btn[id].pressed = 0;
	}
}



//one button can be active
void checkBtnState(void)
{
    uint32_t now = HAL_GetTick();
    static uint32_t lastRepeatPlus  = 0;
    static uint32_t lastRepeatMinus = 0;

    /* PLUS */
    if (btn[BTN_PLUS].pressed || btn[BTN_PLUS].okEvent ) {
        uint32_t held = now - btn[BTN_PLUS].pressTick;
    	if (btn[BTN_PLUS].okEvent  == 1){
    		actionPlusMinusBtn(1);
    		btn[BTN_PLUS].okEvent = 0;
    	}
        else if (now - lastRepeatPlus >= REPEAT_MS) {
            lastRepeatPlus = now;
            actionPlusMinusBtn(held < LONG_PRESS_MS ? 1 : 10);
        }
    }

    /* MINUS */
    else if (btn[BTN_MINUS].pressed || btn[BTN_MINUS].okEvent ) {
        uint32_t held = now - btn[BTN_MINUS].pressTick;
    	if (btn[BTN_PLUS].okEvent  == 1){
    	    actionPlusMinusBtn(1);
    	    btn[BTN_PLUS].okEvent = 0;
    	}
        else if (now - lastRepeatMinus >= REPEAT_MS) {
            lastRepeatMinus = now;
            actionPlusMinusBtn(held < LONG_PRESS_MS ? -1 : -10);
        }
    }

    /* OK (release-latched) */
    else if (btn[BTN_OK].okEvent) {
        btn[BTN_OK].okEvent = 0;
        if (btn[BTN_OK].okIsLong)
            actionLongOk();
        else
            actionOK();
    }

    /* BACK */
    else if (btn[BTN_BACK].okEvent) {
        btn[BTN_BACK].okEvent = 0;
        if (btn[BTN_BACK].okIsLong)
            actionLongBack();
        else
        	actionBack();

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

