/*
 * app.h - the only two functions a port's main() has to call
 */
#ifndef INC_APP_H_
#define INC_APP_H_

/* Call once, after the clock and the peripherals are configured. */
void app_init(void);
/* Call forever. One pass normally takes a few ms and never blocks for long. */
void app_tick(void);

#endif /* INC_APP_H_ */
