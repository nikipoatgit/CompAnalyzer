/*
 * test_lcd.c - display driver against the HD44780 / PCF8574 emulator
 */
#include "app_config.h"
#include "hal_host.h"
#include "host_app.h"
#include "liquidcrystal_i2c.h"
#include "test.h"

#define BUS_BYTES_PER_LCD_BYTE 6u /* two nibbles: set up, EN high, EN low */
#define MAX_UPDATE_BYTES ((1u + LCD_CHARS_PER_UPDATE) * BUS_BYTES_PER_LCD_BYTE)
#define ROW0 "Battery 12.34 V "
#define ROW1 "abcdefghijklmnop"

static char s_model[LCD_ROWS][LCD_COLS + 1]; /* what should be visible */

/* One lcd_update(). Returns the data bytes it put on the bus. A single byte
 * cannot carry a nibble; it may be a presence probe and counts as nothing. */
static uint32_t update(void)
{
	uint64_t start = host_now_us();

	lcd_update(hal_millis());
	uint32_t bytes = (uint32_t)((host_now_us() - start) / HOST_I2C_BYTE_US);

	return bytes > 2 ? bytes - 1u : 0u; /* without the address byte */
}

/* Update until the display is up to date. Returns the data bytes sent. */
static uint32_t flush(void)
{
	uint32_t total = 0;

	for (unsigned i = 0; i <= LCD_ROWS * LCD_COLS; i++) {
		uint32_t bytes = update();

		CHECK(bytes <= MAX_UPDATE_BYTES);
		if (bytes == 0) {
			return total;
		}
		total += bytes;
	}
	TEST_FAIL("lcd_update() never finishes");
	return total;
}

static void draw(const char *row0, const char *row1)
{
	lcd_clear();
	lcd_set_cursor(0, 0);
	lcd_write_string(row0);
	lcd_set_cursor(1, 0);
	lcd_write_string(row1);
}

static bool shows(const char *row0, const char *row1)
{
	return strcmp(lcd_emu_row(0), row0) == 0
			&& strcmp(lcd_emu_row(1), row1) == 0;
}

static void check_rows(const char *row0, const char *row1)
{
	CHECK_STR(lcd_emu_row(0), row0);
	CHECK_STR(lcd_emu_row(1), row1);
}

/* Main loop without the application. */
static void idle(uint32_t ms)
{
	for (uint64_t end = host_now_us() + ms * 1000ull; host_now_us() < end;) {
		lcd_update(hal_millis());
		host_advance_ms(1);
	}
}

static void start(void)
{
	host_reset();
	CHECK(lcd_init(LCD_I2C_ADDR));
	CHECK(lcd_is_online());
}

static void start_with_text(void)
{
	start();
	draw(ROW0, ROW1);
	flush();
	check_rows(ROW0, ROW1);
}

/* ---- initialisation ---- */

TEST(init_follows_the_protocol)
{
	start();
	CHECK(lcd_emu_4bit_mode());
	CHECK(lcd_emu_display_on());
	CHECK(lcd_emu_backlight());
	check_rows("                ", "                ");
	CHECK_STR(lcd_emu_first_violation(), "");
	draw(ROW0, ROW1);
	flush();
	check_rows(ROW0, ROW1);
	CHECK_STR(lcd_emu_first_violation(), "");
}

/* An MCU reset does not reset the display: any state must be accepted. */
TEST(init_after_an_mcu_reset_at_any_point)
{
	for (uint32_t bytes = 0; bytes <= MAX_UPDATE_BYTES; bytes++) {
		start_with_text();
		draw("0123456789012345", "5432109876543210");
		host_i2c_fail_after_bytes(bytes);
		update();
		CHECK(lcd_init(LCD_I2C_ADDR));
		check_rows("                ", "                ");
		draw(ROW0, ROW1);
		flush();
		check_rows(ROW0, ROW1);
	}
}

/* ---- drawing ---- */

TEST(drawing_does_not_touch_the_bus)
{
	start();
	uint64_t before = host_now_us();
	draw(ROW0, ROW1);
	CHECK_EQ(host_now_us(), before);
	check_rows("                ", "                ");
}

/* Every position and length: cut off at the end of the row, never wrapped. */
TEST(clipping)
{
	char text[41];

	start();
	for (unsigned row = 0; row < LCD_ROWS; row++) {
		for (unsigned col = 0; col < LCD_COLS; col++) {
			for (unsigned len = 0; len <= 40; len++) {
				for (unsigned i = 0; i < len; i++) {
					text[i] = (char)('A' + i % 26u);
				}
				text[len] = '\0';
				memset(s_model, ' ', sizeof s_model);
				s_model[0][LCD_COLS] = s_model[1][LCD_COLS] = '\0';
				for (unsigned i = 0; i < len && col + i < LCD_COLS; i++) {
					s_model[row][col + i] = text[i];
				}
				lcd_clear();
				lcd_set_cursor((uint8_t)row, (uint8_t)col);
				lcd_write_string(text);
				flush();
				if (!shows(s_model[0], s_model[1])) {
					TEST_FAIL("row %u, column %u, length %u", row, col, len);
				}
			}
		}
	}
}

/* An out-of-range cursor must stay inside the frame buffer (ASan checks). */
TEST(cursor_out_of_range_is_harmless)
{
	start();
	for (unsigned row = 0; row <= 255; row += 5) {
		for (unsigned col = 0; col <= 255; col += 5) {
			lcd_set_cursor((uint8_t)row, (uint8_t)col);
			lcd_write_string(ROW0 ROW0);
		}
	}
	draw(ROW0, ROW1);
	flush();
	check_rows(ROW0, ROW1);
}

TEST(clear_moves_the_cursor_home)
{
	start();
	lcd_set_cursor(1, 7);
	lcd_clear();
	lcd_write_string("X");
	flush();
	check_rows("X               ", "                ");
}

/* ---- diffing ---- */

TEST(nothing_is_sent_when_nothing_changed)
{
	start_with_text();
	for (int i = 0; i < 100; i++) {
		draw(ROW0, ROW1); /* cleared and redrawn, but the same */
		CHECK_EQ(update(), 0);
	}
	CHECK(lcd_is_online());
}

TEST(one_changed_character_costs_one_address_and_one_character)
{
	start_with_text();
	for (unsigned row = 0; row < LCD_ROWS; row++) {
		for (unsigned col = 0; col < LCD_COLS; col++) {
			lcd_set_cursor((uint8_t)row, (uint8_t)col);
			lcd_write_char('#');
			CHECK_EQ(update(), 2u * BUS_BYTES_PER_LCD_BYTE);
			CHECK_EQ(lcd_emu_row((int)row)[col], '#');
			CHECK_EQ(update(), 0);
		}
	}
	check_rows("################", "################");
	CHECK_STR(lcd_emu_first_violation(), "");
}

/* Random edits: right result, bounded traffic, no clear command (flicker). */
TEST(random_changes)
{
	start_with_text();
	strcpy(s_model[0], ROW0);
	strcpy(s_model[1], ROW1);
	uint32_t clears = lcd_emu_clear_count();

	uint64_t resync_us = 0;

	srand(1);
	for (int round = 0; round < 3000; round++) {
		unsigned changed = 0;

		for (int n = rand() % 20; n > 0; n--) {
			unsigned row = (unsigned)rand() % LCD_ROWS;
			unsigned col = (unsigned)rand() % LCD_COLS;
			char ch = (char)(' ' + rand() % 95);

			lcd_set_cursor((uint8_t)row, (uint8_t)col);
			lcd_write_char(ch);
			s_model[row][col] = ch;
		}
		for (unsigned row = 0; row < LCD_ROWS; row++) {
			const char *visible = lcd_emu_row((int)row);

			for (unsigned col = 0; col < LCD_COLS; col++) {
				changed += visible[col] != s_model[row][col];
			}
		}
		if (host_now_us() - resync_us > (LCD_RESYNC_MS / 2u) * 1000ull) {
			/* keep the automatic refresh out of the byte count: one
			 * reconnection restarts its period */
			host_lcd_set_present(false);
			lcd_resync();
			host_lcd_set_present(true);
			host_advance_ms(LCD_RETRY_MS);
			while (!lcd_is_online() || update() > 0) {
				lcd_update(hal_millis());
				host_advance_ms(1);
			}
			clears = lcd_emu_clear_count();
			resync_us = host_now_us();
		}
		CHECK(flush() <= changed * 2u * BUS_BYTES_PER_LCD_BYTE);
		check_rows(s_model[0], s_model[1]);
	}
	CHECK_EQ(lcd_emu_clear_count(), clears);
	CHECK_STR(lcd_emu_first_violation(), "");
}

TEST(a_full_redraw_takes_the_documented_time)
{
	start();
	draw(ROW1, ROW1);
	for (unsigned i = 0; i < LCD_ROWS * LCD_COLS / LCD_CHARS_PER_UPDATE; i++) {
		uint64_t before = host_now_us();

		lcd_update(hal_millis());
		CHECK(host_now_us() - before <= 3000u);
	}
	check_rows(ROW1, ROW1);
}

/* ---- resync ---- */

TEST(resync_of_a_healthy_display_is_invisible)
{
	start_with_text();
	uint32_t clears = lcd_emu_clear_count();
	uint64_t before = host_now_us();

	lcd_resync();
	CHECK(host_now_us() - before < 15000u);
	check_rows(ROW0, ROW1);
	CHECK(lcd_emu_display_on());
	CHECK(flush() >= LCD_ROWS * LCD_COLS * BUS_BYTES_PER_LCD_BYTE); /* resent */
	check_rows(ROW0, ROW1);
	CHECK_EQ(lcd_emu_clear_count(), clears);
	CHECK_STR(lcd_emu_first_violation(), "");
}

/* Noise swallows 1 to 3 EN pulses at any point of a full redraw. Each block of
 * four characters ends in '1' (0x31): its low nibble can then pair up with the
 * 0x8 of the next address command and form 0x18, "shift display". */
TEST(resync_repairs_lost_nibbles_at_every_position)
{
	/* 8 updates of one address and four characters, two nibbles each */
	const uint32_t nibbles = 8u * 5u * 2u;
	unsigned bad = 0;

	for (uint32_t count = 1; count <= 3; count++) {
		for (uint32_t skip = 0; skip < nibbles; skip++) {
			start();
			lcd_emu_drop_nibbles(skip, count);
			draw("012145618901<=>1", "pqr1tuv1xyz1 111");
			flush();
			lcd_emu_drop_nibbles(0, 0);

			draw(ROW0, ROW1);
			lcd_resync();
			flush();
			if (!shows(ROW0, ROW1) && bad++ == 0) {
				TEST_FAIL("%u nibbles lost after %u: \"%s\" \"%s\"",
						(unsigned)count, (unsigned)skip, lcd_emu_row(0),
						lcd_emu_row(1));
			}
		}
	}
	CHECK_EQ(bad, 0);
}

/* Put a nibble on the bus behind the driver's back. */
static void inject_nibble(uint8_t nibble, uint8_t rs)
{
	uint8_t data = (uint8_t)((nibble << 4) | rs | 0x08u);

	host_advance_us(100);
	lcd_emu_write(data, host_now_us());
	host_advance_us(100);
	lcd_emu_write(data | 0x04u, host_now_us());
	host_advance_us(100);
	lcd_emu_write(data, host_now_us());
}

/* half: a high nibble the controller still waits to complete, -1 = none.
 * Returns false and reports the first case that is not repaired. */
static bool repairs(uint8_t command, int half, uint8_t rs, unsigned *bad)
{
	start_with_text();
	inject_nibble(command >> 4, 0);
	inject_nibble(command & 0x0Fu, 0);
	host_advance_ms(5);
	if (half >= 0) {
		inject_nibble((uint8_t)half, rs);
	}
	lcd_resync();
	flush();
	if (shows(ROW0, ROW1) && lcd_emu_4bit_mode()) {
		return true;
	}
	if ((*bad)++ == 0) {
		TEST_FAIL("command 0x%02X, half byte %d, RS %u: \"%s\" \"%s\"",
				command, half, rs, lcd_emu_row(0), lcd_emu_row(1));
	}
	return false;
}

/* Garbled traffic can execute any command and stop half way through a byte.
 * 0x18..0x1F move the visible window: see the next test. */
TEST(resync_repairs_every_controller_state)
{
	unsigned bad = 0;

	for (unsigned command = 0; command <= 0xFF; command++) {
		if (command >= 0x18 && command <= 0x1F) {
			continue;
		}
		for (int half = -1; half <= 15; half++) {
			repairs((uint8_t)command, half, 0, &bad);
			repairs((uint8_t)command, half, 1, &bad);
		}
	}
	CHECK_EQ(bad, 0);
}

TEST(resync_repairs_a_shifted_display)
{
	unsigned bad = 0;

	for (unsigned command = 0x18; command <= 0x1F; command++) {
		repairs((uint8_t)command, -1, 0, &bad);
	}
	CHECK_EQ(bad, 0);
}

/* Noise during the resync itself: the next one must put it right. */
TEST(resync_hit_by_noise_is_repaired_by_the_next)
{
	unsigned bad = 0;

	for (uint32_t skip = 0; skip < 20; skip++) {
		start_with_text();
		lcd_emu_drop_nibbles(skip, 1);
		lcd_resync();
		flush();
		lcd_emu_drop_nibbles(0, 0);
		lcd_resync();
		flush();
		if (!shows(ROW0, ROW1) && bad++ == 0) {
			TEST_FAIL("nibble %u: \"%s\" \"%s\"", (unsigned)skip,
					lcd_emu_row(0), lcd_emu_row(1));
		}
	}
	CHECK_EQ(bad, 0);
}

/* ---- unplugging and bus errors ---- */

/* While the display is missing the main loop is hardly slowed down: one short
 * probe per LCD_RETRY_MS. */
static void check_probing_is_cheap(uint32_t ms)
{
	uint64_t bus_us = 0;

	for (uint32_t i = 0; i < ms; i++) {
		uint64_t before = host_now_us();

		lcd_update(hal_millis());
		bus_us += host_now_us() - before;
		host_advance_ms(1);
	}
	CHECK(bus_us <= (ms / LCD_RETRY_MS + 1u) * 2u * HOST_I2C_BYTE_US);
}

TEST(display_missing_at_power_up)
{
	host_reset();
	host_lcd_set_present(false);
	uint64_t before = host_now_us();
	CHECK(!lcd_init(LCD_I2C_ADDR));
	CHECK(!lcd_is_online());
	CHECK(host_now_us() - before < 1000u); /* a cheap probe */
	draw(ROW0, ROW1);
	idle(5000);
	CHECK(!lcd_is_online());

	host_lcd_set_present(true);
	idle(LCD_RETRY_MS + 200u);
	CHECK(lcd_is_online());
	check_rows(ROW0, ROW1);
	CHECK_STR(lcd_emu_first_violation(), "");
}

TEST(wrong_address_is_not_online)
{
	host_reset();
	host_lcd_set_address(LCD_I2C_ADDR + 1u);
	CHECK(!lcd_init(LCD_I2C_ADDR));
	CHECK(lcd_init(LCD_I2C_ADDR + 1u));
}

TEST(unplugged_while_drawing_then_replugged)
{
	start_with_text();
	host_lcd_set_present(false);
	draw("new text", "");
	update();
	CHECK(!lcd_is_online());

	check_probing_is_cheap(10000);

	draw(ROW1, ROW0); /* drawn while offline */
	host_lcd_set_present(true);
	idle(LCD_RETRY_MS + 200u);
	CHECK(lcd_is_online());
	check_rows(ROW1, ROW0);
	CHECK_STR(lcd_emu_first_violation(), "");
}

/* Out for 5 s while the text did not change, so nothing was being sent. */
TEST(unplugged_and_replugged_while_the_text_is_static)
{
	start_with_text();
	host_lcd_set_present(false);
	idle(5000);
	host_lcd_set_present(true);
	idle(5000);
	check_rows(ROW0, ROW1);
}

TEST(menu_returns_after_replugging)
{
	host_boot();
	host_lcd_set_present(false);
	host_run_ms(5000);
	host_lcd_set_present(true);
	host_run_ms(5000);
	CHECK_STR(lcd_emu_row(0), "BAT<       CAP  ");
	CHECK_STR(lcd_emu_row(1), "IND        FREQ ");
}

/* A write that stops after any number of bytes. */
TEST(broken_off_write_recovers)
{
	for (uint32_t bytes = 0; bytes < MAX_UPDATE_BYTES; bytes++) {
		start_with_text();
		draw(ROW1, ROW0);
		host_i2c_fail_after_bytes(bytes);
		update();
		CHECK(!lcd_is_online());
		idle(LCD_RETRY_MS + 200u);
		CHECK(lcd_is_online());
		check_rows(ROW1, ROW0);
	}
}

TEST(bus_timeouts_recover)
{
	start_with_text();
	host_i2c_fail(HAL_STATUS_TIMEOUT, 3);
	draw(ROW1, ROW0);
	idle(4u * LCD_RETRY_MS);
	CHECK(lcd_is_online());
	check_rows(ROW1, ROW0);
}

TEST(failure_during_resync_recovers)
{
	start_with_text();
	host_i2c_fail(HAL_STATUS_ERROR, 1);
	lcd_resync();
	CHECK(!lcd_is_online());
	idle(LCD_RETRY_MS + 200u);
	CHECK(lcd_is_online());
	check_rows(ROW0, ROW1);
}

/* hal_millis() wraps while the display is missing. */
TEST(retry_across_the_millis_wrap)
{
	const uint64_t wrap_us = ((uint64_t)UINT32_MAX + 1u) * 1000u;

	for (uint32_t before = 0; before <= 2500; before += 100) {
		host_reset_at(wrap_us - before * 1000ull);
		host_lcd_set_present(false);
		CHECK(!lcd_init(LCD_I2C_ADDR));
		draw(ROW0, ROW1);
		check_probing_is_cheap(1500);
		host_lcd_set_present(true);
		idle(LCD_RETRY_MS + 200u);
		check_rows(ROW0, ROW1);
	}
}

/* ---- backlight ---- */

TEST(backlight_setting_is_kept)
{
	start_with_text();
	lcd_set_backlight(false);
	CHECK(!lcd_emu_backlight());
	check_rows(ROW0, ROW1);
	draw(ROW1, ROW0);
	flush();
	CHECK(!lcd_emu_backlight());
	lcd_resync();
	flush();
	CHECK(!lcd_emu_backlight());
	check_rows(ROW1, ROW0);

	lcd_set_backlight(true);
	CHECK(lcd_emu_backlight());
	check_rows(ROW1, ROW0);
	CHECK_STR(lcd_emu_first_violation(), "");
}

TEST(backlight_changed_while_unplugged)
{
	start_with_text();
	host_lcd_set_present(false);
	lcd_set_backlight(false);
	CHECK(!lcd_is_online());
	host_lcd_set_present(true);
	idle(LCD_RETRY_MS + 200u);
	CHECK(lcd_is_online());
	CHECK(!lcd_emu_backlight());
	check_rows(ROW0, ROW1);
}
