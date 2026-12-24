/*
 * btn.c - button debouncing, short / long / repeat detection
 */
#include "btn.h"
#include "app_config.h"

typedef struct {
	bool raw;             /* last level read */
	bool pressed;         /* debounced level */
	bool armed;           /* false until the button was seen released */
	bool long_sent;
	uint32_t raw_tick;    /* when raw last changed */
	uint32_t press_tick;
	uint32_t repeat_tick;
} btn_state_t;

static btn_state_t s_btn[HAL_BUTTON_COUNT];

void btn_init(void)
{
	uint32_t now = hal_millis();

	for (int i = 0; i < (int)HAL_BUTTON_COUNT; i++) {
		/* Assume "pressed" and unarmed: a line that is stuck low or a button
		 * held during power-up does nothing until it is released once. */
		s_btn[i] = (btn_state_t){ .raw = true, .pressed = true,
				.raw_tick = now };
	}
}

static bool repeats(hal_button_t button)
{
	return button == HAL_BUTTON_PLUS || button == HAL_BUTTON_MINUS;
}

static btn_event_type_t update(hal_button_t button, btn_state_t *b, uint32_t now)
{
	bool raw = hal_button_is_pressed(button);

	if (raw != b->raw) {
		b->raw = raw;
		b->raw_tick = now;
	}

	if (b->raw != b->pressed && now - b->raw_tick >= BTN_DEBOUNCE_MS) {
		b->pressed = b->raw;
		if (b->pressed) {
			b->press_tick = now;
			b->repeat_tick = now;
			b->long_sent = false;
			return (button == HAL_BUTTON_OK) ? BTN_EVENT_NONE : BTN_EVENT_PRESS;
		}
		bool was_armed = b->armed;
		b->armed = true;
		if (button == HAL_BUTTON_OK && was_armed && !b->long_sent) {
			return BTN_EVENT_SHORT;
		}
		return BTN_EVENT_NONE;
	}

	if (!b->pressed || !b->armed || !b->raw) {
		return BTN_EVENT_NONE;
	}

	uint32_t held = now - b->press_tick;

	if (button == HAL_BUTTON_OK && !b->long_sent && held >= BTN_LONG_PRESS_MS) {
		b->long_sent = true;
		return BTN_EVENT_LONG;
	}
	if (repeats(button) && held >= BTN_REPEAT_START_MS
			&& now - b->repeat_tick >= BTN_REPEAT_MS) {
		b->repeat_tick = now;
		return BTN_EVENT_REPEAT;
	}
	return BTN_EVENT_NONE;
}

bool btn_poll(uint32_t now, btn_event_t *event)
{
	for (int i = 0; i < (int)HAL_BUTTON_COUNT; i++) {
		btn_event_type_t type = update((hal_button_t)i, &s_btn[i], now);

		if (type != BTN_EVENT_NONE) {
			event->type = type;
			event->button = (hal_button_t)i;
			event->held_ms = now - s_btn[i].press_tick;
			return true;
		}
	}
	return false;
}
