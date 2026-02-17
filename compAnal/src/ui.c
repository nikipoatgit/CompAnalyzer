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
volatile uint32_t lastPressTick[4] = { 0 };
volatile uint8_t btnEvent[4] = { 0 };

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

	case SCR_BAT_DISCHARGE_VOLTAGE_SET:
		if (DisplayParams.editing) {
			if (DisplayParams.cursor == )
			editBatDischargeCutoffVoltage(direction);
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

	case SCR_BAT_DISCHARGE_VOLTAGE_SET:
		setBatDischargeOK();
		// draw voltage set screen
		break;

	case SCR_BAT_DISCHARGE_CURRENT_SET:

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

	case SCR_BAT_DISCHARGE_VOLTAGE_SET:
		setBatDischargeBack();
		// draw voltage set screen
		break;

	case SCR_BAT_DISCHARGE_CURRENT_SET:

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
	uint32_t now = HAL_GetTick();

	if (GPIO_Pin == PLUS_Pin) {
		if (now - lastPressTick[BTN_PLUS] > DEBOUNCE_MS) {
			lastPressTick[BTN_PLUS] = now;
			btnEvent[BTN_PLUS] = 1;
		}
	} else if (GPIO_Pin == MINUS_Pin) {
		if (now - lastPressTick[BTN_MINUS] > DEBOUNCE_MS) {
			lastPressTick[BTN_MINUS] = now;
			btnEvent[BTN_MINUS] = 1;
		}
	} else if (GPIO_Pin == OK_Pin) {
		if (now - lastPressTick[BTN_OK] > DEBOUNCE_MS) {
			lastPressTick[BTN_OK] = now;
			btnEvent[BTN_OK] = 1;
		}
	} else if (GPIO_Pin == BACK_Pin) {
		if (now - lastPressTick[BTN_BACK] > DEBOUNCE_MS) {
			lastPressTick[BTN_BACK] = now;
			btnEvent[BTN_BACK] = 1;
		}
	}
}

void checkBtnState(void) {
	if (btnEvent[BTN_PLUS]) {
		btnEvent[BTN_PLUS] = 0;
		actionPlusMinusBtn(1);
	}

	if (btnEvent[BTN_MINUS]) {
		btnEvent[BTN_MINUS] = 0;
		actionPlusMinusBtn(-1);
	}

	if (btnEvent[BTN_OK]) {
		btnEvent[BTN_OK] = 0;
		actionOK();
	}

	if (btnEvent[BTN_BACK]) {
		btnEvent[BTN_BACK] = 0;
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

	case SCR_BAT_DISCHARGE_VOLTAGE_SET:
		setBatDischargeVoltageHomePage();
		// draw voltage set screen
		break;

	case SCR_BAT_DISCHARGE_CURRENT_SET:
		setBatDischargeCurrentHomePage();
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

