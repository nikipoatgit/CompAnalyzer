/*
 * home.c
 *
 *  Created on: Feb 9, 2026
 *      Author: nikhi
 */
#include "home.h"

void setHomeOK(void) {
	switch (DisplayParams.cursor) {
	case SCR_HOME_OPTIONS_BAT:
		DisplayParams.ScreenID = SCR_BAT;
		break;
	case SCR_HOME_OPTIONS_CAP:
		DisplayParams.ScreenID = SCR_CAP;
		break;
	case SCR_HOME_OPTIONS_IND:
		DisplayParams.ScreenID = SCR_IND;
		break;
	case SCR_HOME_OPTIONS_FREQ:
		DisplayParams.ScreenID = SCR_FREQ;
		break;
	}
	DisplayParams.cursor = 0;
}

void setHomePage(void) {
	setCursor(0, 0);
	drawItem("BAT", SCR_HOME_OPTIONS_BAT);
	writeString("        ");
	drawItem("CAP", SCR_HOME_OPTIONS_CAP);

	setCursor(2, 0);
	drawItem("IND", SCR_HOME_OPTIONS_IND);
	writeString("       ");
	drawItem("FREQ", SCR_HOME_OPTIONS_FREQ);
}

void setHomeBack(void) {
}
;

