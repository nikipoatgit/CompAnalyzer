/*
 * bat.h - battery screens: menu, voltage monitor, discharge setup and test
 *
 *  Created on: Feb 9, 2026
 *      Author: nikhi
 */
#ifndef INC_BAT_H_
#define INC_BAT_H_

#include "ui.h"

extern const screen_t bat_menu_screen;
extern const screen_t bat_charge_screen;
extern const screen_t bat_setup_screen;
extern const screen_t bat_run_screen;

/* Load the default test parameters. Call once at start-up. */
void bat_init(void);

#endif /* INC_BAT_H_ */
