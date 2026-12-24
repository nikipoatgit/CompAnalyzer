/*
 * test_btn.c - debouncing and short / long / repeat detection of btn.h
 */
#include "app_config.h"
#include "btn.h"
#include "hal_host.h"
#include "test.h"

#define MAX_EVENTS 512
#define PLUS HAL_BUTTON_PLUS
#define MINUS HAL_BUTTON_MINUS
#define OK HAL_BUTTON_OK
#define BACK HAL_BUTTON_BACK

typedef struct {
	btn_event_t event;
	uint32_t at_ms; /* since start() */
} logged_t;

static logged_t s_log[MAX_EVENTS];
static int s_count;
static uint64_t s_start_us;

static uint32_t elapsed_ms(void)
{
	return (uint32_t)((host_now_us() - s_start_us) / 1000u);
}

/* One main-loop pass, as ui_tick() does it. */
static void pass(void)
{
	uint32_t now = hal_millis();
	btn_event_t event;
	int events = 0;

	while (btn_poll(now, &event)) {
		if (++events > (int)HAL_BUTTON_COUNT) {
			TEST_FAIL("btn_poll() never returns false");
			exit(1);
		}
		if (s_count < MAX_EVENTS) {
			s_log[s_count++] = (logged_t){ event, elapsed_ms() };
		}
	}
}

static void run_step(uint32_t ms, uint32_t step)
{
	for (uint32_t t = 0; t < ms; t += step) {
		pass();
		host_advance_ms(step);
	}
}

static void run(uint32_t ms)
{
	run_step(ms, 1);
}

static void set(hal_button_t button, bool pressed)
{
	host_button_set(button, pressed);
}

/* Contacts that chatter for ms and end at the given level. */
static void bounce(hal_button_t button, bool final, uint32_t ms)
{
	static const uint8_t durations[] = { 1, 3, 2, 7, 1, 1, 5, 2 };
	bool level = final;
	uint32_t t = 0;

	for (unsigned i = 0; t < ms; i++) {
		uint32_t d = durations[i % sizeof durations];

		set(button, level);
		run(d);
		t += d;
		level = !level;
	}
	set(button, final);
}

static void start_at(uint64_t us)
{
	s_count = 0;
	host_reset_at(us);
	btn_init();
	run(BTN_DEBOUNCE_MS * 3u);
	CHECK_EQ(s_count, 0);
	s_start_us = host_now_us();
}

static void start(void)
{
	start_at(0);
}

static int count_of(btn_event_type_t type, hal_button_t button)
{
	int n = 0;

	for (int i = 0; i < s_count; i++) {
		n += s_log[i].event.type == type && s_log[i].event.button == button;
	}
	return n;
}

static void check_event(int i, btn_event_type_t type, hal_button_t button)
{
	if (i >= s_count) {
		TEST_FAIL("event %d is missing, only %d logged", i, s_count);
		return;
	}
	CHECK_EQ(s_log[i].event.type, type);
	CHECK_EQ(s_log[i].event.button, button);
}

static void check_near(uint32_t actual, uint32_t expected, uint32_t tolerance)
{
	if (actual + tolerance < expected || actual > expected + tolerance) {
		TEST_FAIL("%u ms, expected %u +- %u", (unsigned)actual,
				(unsigned)expected, (unsigned)tolerance);
	}
}

TEST(nothing_pressed_gives_no_event)
{
	start();
	run(10000);
	CHECK_EQ(s_count, 0);
}

TEST(press_is_reported_once_while_still_held)
{
	const hal_button_t buttons[] = { PLUS, MINUS, BACK };

	for (int i = 0; i < 3; i++) {
		start();
		set(buttons[i], true);
		run(BTN_DEBOUNCE_MS + 5u);
		CHECK_EQ(s_count, 1);
		check_event(0, BTN_EVENT_PRESS, buttons[i]);
		check_near(s_log[0].at_ms, BTN_DEBOUNCE_MS, 1);
		CHECK_EQ(s_log[0].event.held_ms, 0);
		run(200);
		set(buttons[i], false);
		run(500);
		CHECK_EQ(s_count, 1);
	}
}

TEST(ok_is_reported_on_release)
{
	start();
	set(OK, true);
	run(300);
	CHECK_EQ(s_count, 0);
	set(OK, false);
	run(500);
	CHECK_EQ(s_count, 1);
	check_event(0, BTN_EVENT_SHORT, OK);
	check_near(s_log[0].at_ms, 300 + BTN_DEBOUNCE_MS, 1);
	check_near(s_log[0].event.held_ms, 300, 2);
}

TEST(glitches_shorter_than_the_debounce_time_are_ignored)
{
	for (int button = 0; button < (int)HAL_BUTTON_COUNT; button++) {
		start();
		for (uint32_t width = 1; width < BTN_DEBOUNCE_MS; width++) {
			set((hal_button_t)button, true);
			run(width);
			set((hal_button_t)button, false);
			run(width);
		}
		run(500);
		CHECK_EQ(s_count, 0);
	}
}

/* A dropout while held must neither end the press nor start another one. */
TEST(short_dropouts_do_not_split_a_press)
{
	start();
	set(OK, true);
	run(100);
	for (int i = 0; i < 20; i++) {
		set(OK, false);
		run(BTN_DEBOUNCE_MS / 2u);
		set(OK, true);
		run(40);
	}
	CHECK_EQ(s_count, 0);
	set(OK, false);
	run(200);
	CHECK_EQ(s_count, 1);
	check_event(0, BTN_EVENT_SHORT, OK);
}

TEST(contact_bounce_on_press_and_release_gives_one_event)
{
	for (uint32_t chatter = 1; chatter <= 60; chatter++) {
		for (int button = 0; button < (int)HAL_BUTTON_COUNT; button++) {
			start();
			bounce((hal_button_t)button, true, chatter);
			run(150);
			bounce((hal_button_t)button, false, chatter);
			run(300);
			CHECK_EQ(s_count, 1);
			check_event(0, button == (int)OK ? BTN_EVENT_SHORT
					: BTN_EVENT_PRESS, (hal_button_t)button);
		}
	}
}

TEST(every_click_of_a_fast_series_counts)
{
	start();
	for (int i = 0; i < 50; i++) {
		bounce(PLUS, true, 5);
		run(BTN_DEBOUNCE_MS + 10u);
		bounce(PLUS, false, 5);
		run(BTN_DEBOUNCE_MS + 10u);
	}
	CHECK_EQ(count_of(BTN_EVENT_PRESS, PLUS), 50);
	CHECK_EQ(s_count, 50);
}

TEST(ok_released_before_the_long_press_time_is_short)
{
	start();
	set(OK, true);
	run(BTN_LONG_PRESS_MS - 10u);
	bounce(OK, false, 10);
	run(3000);
	CHECK_EQ(s_count, 1);
	check_event(0, BTN_EVENT_SHORT, OK);
}

TEST(long_press_fires_once_while_held_and_suppresses_short)
{
	start();
	bounce(OK, true, 15);
	run(20000);
	CHECK_EQ(s_count, 1);
	check_event(0, BTN_EVENT_LONG, OK);
	CHECK_EQ(s_log[0].event.held_ms, BTN_LONG_PRESS_MS);
	check_near(s_log[0].at_ms, BTN_LONG_PRESS_MS + BTN_DEBOUNCE_MS + 15u, 10);
	bounce(OK, false, 15);
	run(1000);
	CHECK_EQ(s_count, 1);

	/* and the next click is an ordinary one */
	set(OK, true);
	run(100);
	set(OK, false);
	run(100);
	CHECK_EQ(s_count, 2);
	check_event(1, BTN_EVENT_SHORT, OK);
}

TEST(plus_and_minus_repeat_while_held)
{
	const hal_button_t buttons[] = { PLUS, MINUS };

	for (int b = 0; b < 2; b++) {
		start();
		set(buttons[b], true);
		run(BTN_DEBOUNCE_MS + BTN_REPEAT_START_MS + 10u * BTN_REPEAT_MS + 50u);
		set(buttons[b], false);
		run(1000);

		CHECK_EQ(s_count, 12);
		check_event(0, BTN_EVENT_PRESS, buttons[b]);
		for (int i = 1; i < s_count; i++) {
			check_event(i, BTN_EVENT_REPEAT, buttons[b]);
			check_near(s_log[i].event.held_ms, BTN_REPEAT_START_MS
					+ (uint32_t)(i - 1) * BTN_REPEAT_MS, 2);
		}
	}
}

TEST(no_repeat_before_the_repeat_start_time)
{
	start();
	set(PLUS, true);
	run(BTN_REPEAT_START_MS);
	set(PLUS, false);
	run(1000);
	CHECK_EQ(s_count, 1);
}

TEST(back_neither_repeats_nor_goes_long)
{
	start();
	set(BACK, true);
	run(10000);
	set(BACK, false);
	run(1000);
	CHECK_EQ(s_count, 1);
}

/* Held at power-up: silent until released once, then normal. */
TEST(buttons_held_at_boot_do_nothing_until_released)
{
	for (int button = 0; button < (int)HAL_BUTTON_COUNT; button++) {
		hal_button_t b = (hal_button_t)button;

		s_count = 0;
		host_reset();
		set(b, true);
		btn_init();
		run(10000);
		bounce(b, false, 15);
		run(1000);
		CHECK_EQ(s_count, 0);

		set(b, true);
		run(100);
		set(b, false);
		run(100);
		CHECK_EQ(s_count, 1);
		check_event(0, b == OK ? BTN_EVENT_SHORT : BTN_EVENT_PRESS, b);
	}
}

TEST(a_stuck_button_does_not_block_the_others)
{
	for (int stuck = 0; stuck < (int)HAL_BUTTON_COUNT; stuck++) {
		s_count = 0;
		host_reset();
		set((hal_button_t)stuck, true);
		btn_init();
		run(100);
		for (int button = 0; button < (int)HAL_BUTTON_COUNT; button++) {
			if (button != stuck) {
				set((hal_button_t)button, true);
				run(100);
				set((hal_button_t)button, false);
				run(100);
			}
		}
		CHECK_EQ(s_count, 3);
		CHECK_EQ(count_of(BTN_EVENT_PRESS, (hal_button_t)stuck), 0);
		CHECK_EQ(count_of(BTN_EVENT_SHORT, (hal_button_t)stuck), 0);
	}
}

TEST(all_buttons_at_once)
{
	start();
	for (int button = 0; button < (int)HAL_BUTTON_COUNT; button++) {
		set((hal_button_t)button, true);
	}
	run(100);
	CHECK_EQ(s_count, 3); /* all delivered in the same pass */
	CHECK_EQ(s_log[0].at_ms, s_log[2].at_ms);
	run(BTN_LONG_PRESS_MS);
	for (int button = 0; button < (int)HAL_BUTTON_COUNT; button++) {
		set((hal_button_t)button, false);
	}
	run(500);

	CHECK_EQ(count_of(BTN_EVENT_PRESS, PLUS), 1);
	CHECK_EQ(count_of(BTN_EVENT_PRESS, MINUS), 1);
	CHECK_EQ(count_of(BTN_EVENT_PRESS, BACK), 1);
	CHECK_EQ(count_of(BTN_EVENT_LONG, OK), 1);
	CHECK_EQ(count_of(BTN_EVENT_SHORT, OK), 0);
	/* held 2080 ms after debouncing: repeats at 1000, 1100 ... 2000 */
	CHECK_EQ(count_of(BTN_EVENT_REPEAT, PLUS), 11);
	CHECK_EQ(count_of(BTN_EVENT_REPEAT, MINUS), 11);
	CHECK_EQ(s_count, 3 + 1 + 22);
}

TEST(buttons_are_independent)
{
	start();
	set(OK, true);
	run(500);
	set(BACK, true);
	run(100);
	set(BACK, false);
	run(100);
	set(OK, false);
	run(100);
	CHECK_EQ(s_count, 2);
	check_event(0, BTN_EVENT_PRESS, BACK);
	check_event(1, BTN_EVENT_SHORT, OK);
}

/* The loop may be held up, e.g. by the display. */
TEST(slow_main_loop)
{
	for (uint32_t step = 2; step <= 60; step++) {
		start();
		set(OK, true);
		run_step(4u * step + 40u, step);
		set(OK, false);
		run_step(4u * step + 40u, step);
		CHECK_EQ(s_count, 1);
		check_event(0, BTN_EVENT_SHORT, OK);

		set(PLUS, true);
		run_step(4u * step + 40u, step);
		set(PLUS, false);
		run_step(4u * step + 40u, step);
		CHECK_EQ(s_count, 2);
		check_event(1, BTN_EVENT_PRESS, PLUS);
	}
}

static void wrap_scenario(void)
{
	bounce(OK, true, 10);
	run(BTN_LONG_PRESS_MS + 100u);
	bounce(OK, false, 10);
	run(50);
	set(PLUS, true);
	run(BTN_REPEAT_START_MS + 300u);
	set(PLUS, false);
	run(50);
	set(OK, true);
	run(100);
	set(OK, false);
	run(100);
}

/* The same input must give the same events wherever hal_millis() wraps. */
TEST(millis_wrap_around_changes_nothing)
{
	static logged_t reference[MAX_EVENTS];
	const uint64_t wrap_us = ((uint64_t)UINT32_MAX + 1u) * 1000u;
	int expected;

	start();
	wrap_scenario();
	expected = s_count;
	CHECK_EQ(count_of(BTN_EVENT_LONG, OK), 1);
	CHECK_EQ(count_of(BTN_EVENT_SHORT, OK), 1);
	CHECK_EQ(count_of(BTN_EVENT_PRESS, PLUS), 1);
	CHECK(count_of(BTN_EVENT_REPEAT, PLUS) >= 3);
	memcpy(reference, s_log, sizeof reference);

	for (uint32_t before = 0; before < 4000; before += 7) {
		start_at(wrap_us - (uint64_t)before * 1000u);
		wrap_scenario();
		CHECK_EQ(s_count, expected);
		for (int i = 0; i < expected; i++) {
			CHECK_EQ(s_log[i].at_ms, reference[i].at_ms);
			CHECK_EQ(s_log[i].event.type, reference[i].event.type);
			CHECK_EQ(s_log[i].event.button, reference[i].event.button);
			CHECK_EQ(s_log[i].event.held_ms, reference[i].event.held_ms);
		}
	}
}

/* Untouched for longer than half and whole counter periods. */
TEST(works_after_weeks_without_a_press)
{
	const uint64_t day_us = 86400u * 1000000ull;

	for (int days = 10; days <= 60; days += 5) {
		start();
		host_advance_us((uint64_t)days * day_us);
		run(5);
		CHECK_EQ(s_count, 0);
		set(BACK, true);
		run(BTN_DEBOUNCE_MS / 2u);
		CHECK_EQ(s_count, 0); /* still debounced */
		run(100);
		CHECK_EQ(s_count, 1);
	}
}
