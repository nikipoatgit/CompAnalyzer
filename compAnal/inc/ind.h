/*
 * ind.h - inductance meter screen
 *
 *  Created on: Feb 9, 2026
 *      Author: nikhi
 */
#ifndef INC_IND_H_
#define INC_IND_H_

#include "ui.h"

extern const screen_t ind_screen;

/* L of an LC oscillator that runs at hz with a capacitor of ref_pf. */
float ind_nanohenry(float hz, float ref_pf);

#endif /* INC_IND_H_ */
