/*
 * bat.h - battery screens: menu, discharge setup and test
 *
 *  Created on: Feb 9, 2026
 *      Author: nikhi
 */
#ifndef INC_BAT_H_
#define INC_BAT_H_

#include "ui.h"

extern const screen_t bat_menu_screen;
extern const screen_t bat_setup_screen;
extern const screen_t bat_run_screen;

/* Load the default test parameters. Call once at start-up. */
void bat_init(void);

/* ---- shared with the charging screens ---- */
void bat_vbat_enter(uint32_t now);
void bat_vbat_tick(uint32_t now);
void bat_draw_vbat(void);
/* Both rows: charge moved, time, voltage and the voltage that ends it, or, once
 * it has ended, result (at most 8 characters) in its place. */
void bat_draw_progress(uint32_t mah, uint32_t elapsed_ms, uint32_t v_cv,
		uint32_t limit_cv, const char *result);

#endif /* INC_BAT_H_ */
