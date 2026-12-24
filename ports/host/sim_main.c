/*
 * sim_main.c - the application in a terminal
 *
 *   companalyzer_sim                            interactive
 *   companalyzer_sim --script "o,wait500,+,o"   print the screen after each step
 */
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include "app.h"
#include "app_config.h"
#include "host_app.h"

#define KEY_QUEUE_SIZE 8u
#define KEY_PRESS_MS 60u
#define KEY_GAP_MS 60u
#define KEY_HOLD_MS 4000u
#define FRAME_MS 50u
#define MAX_LAG_US 200000u /* do not try to catch up after a stop */

static host_battery_t s_battery;
static double s_cap_pf = 100000.0;
static double s_freq_hz = 1000.0;

/* ---- parts connected to the simulated board ------------------------------ */

static void connect_parts(void)
{
	s_battery = host_battery_default();
	host_battery_set_model(&s_battery);
	host_cap_set_pf(s_cap_pf);
	host_freq_set_hz(s_freq_hz);
}

/* A new, full battery. */
static void set_battery(double mv)
{
	s_battery.empty_mv += mv - s_battery.full_mv;
	s_battery.full_mv = mv;
	host_battery_set_model(&s_battery);
}

static void set_cap(double pf)
{
	s_cap_pf = pf;
	host_cap_set_pf(pf);
}

static void set_freq(double hz)
{
	s_freq_hz = hz;
	host_freq_set_hz(hz);
}

static void print_screen(void)
{
	printf("  +----------------+\n  |%s|\n  |%s|\n  +----------------+\n",
			lcd_emu_row(0), lcd_emu_row(1));
}

/* ---- script -------------------------------------------------------------- */

static const char SCRIPT_HELP[] =
	"steps, separated by commas:\n"
	"  + - o b      click PLUS, MINUS, OK, BACK\n"
	"  O            long press of OK\n"
	"  P M          hold PLUS, MINUS for 4 s\n"
	"  waitN        run for N ms\n"
	"  bat=MV       connect a full battery of MV millivolt\n"
	"  cap=PF       connect a capacitor of PF picofarad\n"
	"  freq=HZ      apply a signal of HZ hertz\n";

static bool parse_number(const char *text, double max, double *value)
{
	char *end;

	*value = strtod(text, &end);
	return end != text && *end == '\0' && *value >= 0.0 && *value <= max;
}

static bool run_step(const char *step)
{
	double value;

	if (strcmp(step, "+") == 0) {
		host_click(HAL_BUTTON_PLUS);
	} else if (strcmp(step, "-") == 0) {
		host_click(HAL_BUTTON_MINUS);
	} else if (strcmp(step, "o") == 0) {
		host_click(HAL_BUTTON_OK);
	} else if (strcmp(step, "b") == 0) {
		host_click(HAL_BUTTON_BACK);
	} else if (strcmp(step, "O") == 0) {
		host_long_press(HAL_BUTTON_OK);
	} else if (strcmp(step, "P") == 0) {
		host_hold(HAL_BUTTON_PLUS, KEY_HOLD_MS);
	} else if (strcmp(step, "M") == 0) {
		host_hold(HAL_BUTTON_MINUS, KEY_HOLD_MS);
	} else if (strncmp(step, "wait", 4) == 0
			&& parse_number(step + 4, UINT32_MAX, &value)) {
		host_run_ms((uint32_t)value);
	} else if (strncmp(step, "bat=", 4) == 0
			&& parse_number(step + 4, 1e6, &value)) {
		set_battery(value);
	} else if (strncmp(step, "cap=", 4) == 0
			&& parse_number(step + 4, 1e12, &value)) {
		set_cap(value);
	} else if (strncmp(step, "freq=", 5) == 0
			&& parse_number(step + 5, 1e8, &value)) {
		set_freq(value);
	} else {
		return false;
	}
	return true;
}

static int run_script(const char *script)
{
	char *copy = strdup(script);
	int result = 0;

	if (copy == NULL) {
		return 1;
	}
	host_boot();
	connect_parts();
	printf("boot\n");
	print_screen();
	for (char *step = strtok(copy, ", "); step != NULL;
			step = strtok(NULL, ", ")) {
		if (!run_step(step)) {
			fprintf(stderr, "unknown step \"%s\"\n%s", step, SCRIPT_HELP);
			result = 2;
			break;
		}
		printf("%s   duty %u, battery %.0f mV\n", step, host_load_duty(),
				host_battery_mv());
		print_screen();
	}
	free(copy);
	if (lcd_emu_violations() > 0) {
		fprintf(stderr, "LCD protocol violations: %u, first: %s\n",
				lcd_emu_violations(), lcd_emu_first_violation());
		result = 1;
	}
	return result;
}

/* ---- terminal ------------------------------------------------------------ */

static struct termios s_saved_termios;
static volatile sig_atomic_t s_raw_mode;
static volatile sig_atomic_t s_quit;

/* Only async-signal-safe calls: also used by the crash handler. */
static void restore_terminal(void)
{
	static const char leave[] = "\033[?25h\033[?1049l";

	if (s_raw_mode) {
		s_raw_mode = 0;
		(void)!write(STDOUT_FILENO, leave, sizeof leave - 1u);
		(void)tcsetattr(STDIN_FILENO, TCSANOW, &s_saved_termios);
	}
}

static void on_quit_signal(int number)
{
	(void)number;
	s_quit = 1;
}

static void on_crash(int number)
{
	restore_terminal();
	(void)raise(number); /* SA_RESETHAND: now the default action */
}

static bool enter_raw_mode(void)
{
	static const int quit_signals[] = { SIGINT, SIGTERM, SIGHUP, SIGQUIT };
	static const int crash_signals[] = { SIGSEGV, SIGABRT, SIGBUS, SIGFPE,
			SIGILL };
	struct sigaction action = { .sa_handler = on_quit_signal };
	struct termios raw;

	if (tcgetattr(STDIN_FILENO, &s_saved_termios) != 0) {
		return false;
	}
	(void)atexit(restore_terminal);
	sigemptyset(&action.sa_mask);
	for (size_t i = 0; i < sizeof quit_signals / sizeof *quit_signals; i++) {
		(void)sigaction(quit_signals[i], &action, NULL);
	}
	action.sa_handler = on_crash;
	action.sa_flags = SA_RESETHAND;
	for (size_t i = 0; i < sizeof crash_signals / sizeof *crash_signals; i++) {
		(void)sigaction(crash_signals[i], &action, NULL);
	}

	raw = s_saved_termios;
	raw.c_lflag &= ~(tcflag_t)(ICANON | ECHO);
	raw.c_cc[VMIN] = 0;
	raw.c_cc[VTIME] = 0;
	raw.c_cc[VSUSP] = _POSIX_VDISABLE; /* Ctrl-Z would leave the mode on */
	s_raw_mode = 1;
	if (tcsetattr(STDIN_FILENO, TCSANOW, &raw) != 0) {
		s_raw_mode = 0;
		return false;
	}
	printf("\033[?1049h\033[?25l\033[2J");
	return true;
}

/* ---- interactive --------------------------------------------------------- */

typedef struct {
	hal_button_t button;
	uint32_t hold_ms;
} key_press_t;

static key_press_t s_queue[KEY_QUEUE_SIZE];
static unsigned s_queued;
static uint64_t s_release_us; /* of s_queue[0], 0 = not pressed yet */
static uint64_t s_next_press_us;
static unsigned s_speed = 1;

/* A terminal reports no key release, so each key becomes a timed press. */
static void queue_press(hal_button_t button, uint32_t hold_ms)
{
	if (s_queued < KEY_QUEUE_SIZE) {
		s_queue[s_queued++] = (key_press_t){ button, hold_ms };
	}
}

static void update_buttons(void)
{
	uint64_t now = host_now_us();

	if (s_queued == 0) {
		return;
	}
	if (s_release_us == 0 && now >= s_next_press_us) {
		host_button_set(s_queue[0].button, true);
		s_release_us = now + s_queue[0].hold_ms * 1000u;
	} else if (s_release_us != 0 && now >= s_release_us) {
		host_button_set(s_queue[0].button, false);
		s_release_us = 0;
		s_next_press_us = now + KEY_GAP_MS * 1000u;
		s_queued--;
		memmove(s_queue, s_queue + 1, s_queued * sizeof *s_queue);
	}
}

static void handle_key(char key)
{
	switch (key) {
	case '+': case '=': queue_press(HAL_BUTTON_PLUS, KEY_PRESS_MS); break;
	case '-': queue_press(HAL_BUTTON_MINUS, KEY_PRESS_MS); break;
	case 'o': queue_press(HAL_BUTTON_OK, KEY_PRESS_MS); break;
	case 'b': queue_press(HAL_BUTTON_BACK, KEY_PRESS_MS); break;
	case 'O': queue_press(HAL_BUTTON_OK, BTN_LONG_PRESS_MS + 100u); break;
	case 'P': queue_press(HAL_BUTTON_PLUS, KEY_HOLD_MS); break;
	case 'M': queue_press(HAL_BUTTON_MINUS, KEY_HOLD_MS); break;
	case 'v': set_battery(s_battery.full_mv >= 50.0
			? s_battery.full_mv - 50.0 : 0.0); break;
	case 'V': set_battery(s_battery.full_mv + 50.0); break;
	case 'c': set_cap(s_cap_pf > 1.0 ? s_cap_pf / 10.0 : 0.0); break;
	case 'C': set_cap(s_cap_pf > 0.0 ? s_cap_pf * 10.0 : 1.0); break;
	case 'f': set_freq(s_freq_hz > 0.1 ? s_freq_hz / 2.0 : 0.0); break;
	case 'F': set_freq(s_freq_hz > 0.0 ? s_freq_hz * 2.0 : 1.0); break;
	case 't': s_speed = (s_speed >= 100u) ? 1u : s_speed * 10u; break;
	case 'q': s_quit = 1; break;
	default: break;
	}
}

static void draw_terminal(void)
{
	printf("\033[H\033[1mCompAnalyzer simulator\033[0m\n\n");
	print_screen();
	printf("\n  load duty  %4u%s  %.0f mA\033[K\n", host_load_duty(),
			host_load_emergency() ? " EMERGENCY OFF" : "",
			host_load_current_ma());
	printf("  battery    %.0f mV, %.2f mAh drawn\033[K\n", host_battery_mv(),
			host_battery_drawn_mah());
	printf("  capacitor  %g nF\033[K\n", s_cap_pf / 1000.0);
	printf("  frequency  %g Hz\033[K\n", s_freq_hz);
	printf("  time       %.1f s, speed x%u\033[K\n",
			(double)host_now_us() / 1e6, s_speed);
	if (lcd_emu_violations() > 0) {
		printf("  LCD protocol violations %u: %s\033[K\n",
				lcd_emu_violations(), lcd_emu_first_violation());
	}
	printf("\n  + - o b  buttons        O    long OK\033[K\n"
			"  P M      hold + / -     t    speed x1 x10 x100\033[K\n"
			"  v V      battery        c C  capacitor\033[K\n"
			"  f F      frequency      q    quit\033[K\n");
	fflush(stdout);
}

static uint64_t real_us(void)
{
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);
	return (uint64_t)now.tv_sec * 1000000u + (uint64_t)now.tv_nsec / 1000u;
}

/* Wait up to 1 ms for keys. False once the terminal is gone. */
static bool read_keys(void)
{
	struct pollfd input = { .fd = STDIN_FILENO, .events = POLLIN };
	char keys[16];
	ssize_t count;

	if (poll(&input, 1, 1) <= 0) {
		return true; /* timeout or signal */
	}
	count = read(STDIN_FILENO, keys, sizeof keys);
	if (count <= 0) {
		return count < 0 && errno == EINTR;
	}
	if (keys[0] != '\033') { /* ignore cursor keys and the like */
		for (ssize_t i = 0; i < count; i++) {
			handle_key(keys[i]);
		}
	}
	return true;
}

static int run_interactive(void)
{
	uint64_t last_real, last_frame = 0;
	uint64_t debt_us = 0; /* simulated time still to run */

	if (!enter_raw_mode()) {
		fprintf(stderr, "not a terminal, use --script\n%s", SCRIPT_HELP);
		return 2;
	}
	host_reset();
	connect_parts();
	app_init();

	last_real = real_us();
	while (!s_quit && read_keys()) {
		uint64_t now = real_us();
		uint64_t passed = now - last_real;

		last_real = now;
		if (passed > MAX_LAG_US) {
			passed = MAX_LAG_US;
		}
		debt_us += passed * s_speed;
		while (debt_us >= 1000u) {
			uint64_t before = host_now_us();
			uint64_t took;

			update_buttons();
			host_run_ms(1);
			took = host_now_us() - before;
			debt_us -= (took < debt_us) ? took : debt_us;
		}
		if (now - last_frame >= FRAME_MS * 1000u) {
			last_frame = now;
			draw_terminal();
		}
	}
	return 0;
}

int main(int argc, char **argv)
{
	if (argc == 1) {
		return run_interactive();
	}
	if (argc == 3 && strcmp(argv[1], "--script") == 0) {
		return run_script(argv[2]);
	}
	fprintf(stderr, "usage: %s [--script STEPS]\n%s", argv[0], SCRIPT_HELP);
	return 2;
}
