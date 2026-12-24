/*
 * host_app.h - drive the whole application on the simulated board
 */
#ifndef HOST_APP_H_
#define HOST_APP_H_

#include <stdbool.h>
#include <stdint.h>
#include "hal_host.h"
#include "lcd_emulator.h"

/* host_reset() + app_init() + enough time for the home menu to appear. To set
 * something up before power-on, do these steps separately. */
void host_boot(void);

/* Call app_tick() for ms simulated milliseconds, one pass per millisecond (or
 * however long a pass takes). host_run_step_ms() uses a longer pass, to get
 * through a discharge test of many hours quickly. */
void host_run_ms(uint32_t ms);
void host_run_step_ms(uint32_t ms, uint32_t step_ms);

/* These return after the display has been updated. */
void host_click(hal_button_t button);
void host_hold(hal_button_t button, uint32_t ms);
void host_long_press(hal_button_t button);

/* Run until the display shows text (within one row). False after max_ms. */
bool host_wait_text(const char *text, uint32_t max_ms);
bool host_screen_has(const char *text);

#endif /* HOST_APP_H_ */
