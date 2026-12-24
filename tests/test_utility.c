/*
 * test_utility.c - number formatting of utility.h, checked against snprintf
 */
#include <float.h>
#include <math.h>
#include "test.h"
#include "utility.h"

#define GUARD 0x5A
#define MAX_REPORTS 10

/* A buffer that shows writes past UTIL_FORMAT_SIZE and stale contents. */
typedef struct {
	char text[UTIL_FORMAT_SIZE];
	char guard[4];
} buffer_t;

static void prepare(buffer_t *b)
{
	memset(b, GUARD, sizeof *b);
}

static void check_guard(const buffer_t *b)
{
	for (unsigned i = 0; i < sizeof b->guard; i++) {
		CHECK_EQ(b->guard[i], GUARD);
	}
}

static void expect_text(const char *actual, const char *expected, double value)
{
	if (strcmp(actual, expected) != 0) {
		TEST_FAIL("%.9g gives \"%s\", expected \"%s\"", value, actual,
				expected);
		if (test_failures >= MAX_REPORTS) {
			exit(1);
		}
	}
}

/* ---- util_format_fixed ---- */

static void check_fixed(uint32_t value, int int_digits, int decimals)
{
	buffer_t b;
	char expected[24];
	uint64_t limit = 1;
	uint64_t scale = 1;
	uint64_t v = value;

	for (int i = 0; i < int_digits + decimals; i++) {
		limit *= 10u;
	}
	for (int i = 0; i < decimals; i++) {
		scale *= 10u;
	}
	if (v >= limit) {
		v = limit - 1u;
	}
	int n = snprintf(expected, sizeof expected, "%0*u", int_digits,
			(unsigned)(v / scale));
	if (decimals > 0) {
		snprintf(expected + n, sizeof expected - (size_t)n, ".%0*u", decimals,
				(unsigned)(v % scale));
	}

	prepare(&b);
	util_format_fixed(b.text, value, (uint8_t)int_digits, (uint8_t)decimals);
	expect_text(b.text, expected, value);
	check_guard(&b);
}

TEST(fixed_examples_of_the_header)
{
	char s[UTIL_FORMAT_SIZE];

	util_format_fixed(s, 6767, 2, 2);
	CHECK_STR(s, "67.67");
	util_format_fixed(s, 1100, 1, 3);
	CHECK_STR(s, "1.100");
	util_format_fixed(s, 123, 5, 0);
	CHECK_STR(s, "00123");
	util_format_fixed(s, 100000, 5, 0);
	CHECK_STR(s, "99999");
}

/* Every format, at every power of ten, power of two and around UINT32_MAX. */
TEST(fixed_boundaries_of_every_format)
{
	for (int i = 1; i <= 9; i++) {
		for (int d = 0; d <= 4; d++) {
			for (int64_t delta = -3; delta <= 3; delta++) {
				for (uint64_t p = 1; p <= 10000000000u; p *= 10u) {
					for (int m = 1; m <= 9; m++) {
						int64_t v = (int64_t)p * m + delta;

						if (v >= 0 && v <= (int64_t)UINT32_MAX) {
							check_fixed((uint32_t)v, i, d);
						}
					}
				}
				for (int bit = 0; bit <= 32; bit++) {
					int64_t v = (int64_t)(1ull << bit) + delta;

					if (v >= 0 && v <= (int64_t)UINT32_MAX) {
						check_fixed((uint32_t)v, i, d);
					}
				}
			}
		}
	}
}

/* All values of every format with up to five digits, and some that saturate. */
TEST(fixed_every_value_of_the_short_formats)
{
	for (int i = 1; i <= 5; i++) {
		for (int d = 0; d <= 4 && i + d <= 5; d++) {
			uint32_t limit = 1;

			for (int n = 0; n < i + d; n++) {
				limit *= 10u;
			}
			for (uint32_t v = 0; v < limit + limit / 10u; v++) {
				check_fixed(v, i, d);
			}
		}
	}
}

TEST(fixed_spread_over_the_32_bit_range)
{
	for (int i = 1; i <= 9; i++) {
		for (int d = 0; d <= 4; d++) {
			for (uint64_t v = 0; v <= UINT32_MAX; v += 429497u) {
				check_fixed((uint32_t)v, i, d);
			}
		}
	}
}

/* ---- util_blank_leading_zeros ---- */

TEST(blanking)
{
	static const char *const cases[][2] = {
		{ "00120", "  120" }, { "00.50", " 0.50" }, /* from the header */
		{ "00000", "    0" }, { "00.00", " 0.00" }, { "0", "0" }, { "", "" },
		{ "0.000", "0.000" }, { "12345", "12345" }, { "10000", "10000" },
		{ "10.00", "10.00" }, { "01.05", " 1.05" }, { "09", " 9" },
	};

	for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
		char text[16];

		strcpy(text, cases[i][0]);
		util_blank_leading_zeros(text);
		CHECK_STR(text, cases[i][1]);
	}
}

TEST(blanking_equals_space_padding)
{
	for (uint32_t v = 0; v < 100000; v++) {
		char text[UTIL_FORMAT_SIZE];
		char expected[24];

		util_format_fixed(text, v, 5, 0);
		util_blank_leading_zeros(text);
		snprintf(expected, sizeof expected, "%5u", (unsigned)v);
		expect_text(text, expected, v);

		util_format_fixed(text, v, 3, 2);
		util_blank_leading_zeros(text);
		snprintf(expected, sizeof expected, "%3u.%02u", (unsigned)(v / 100u),
				(unsigned)(v % 100u));
		expect_text(text, expected, v);
	}
}

/* ---- util_format_si ---- */

/* Five significant digits, prefix chosen from the value as it is displayed. */
static void si_reference(char *out, size_t size, double value,
		const char *prefixes)
{
	if (!(value > 0.0)) {
		value = 0.0;
	}
	while (floor(value * 100.0 + 0.5) >= 100000.0 && prefixes[1] != '\0') {
		value /= 1000.0;
		prefixes++;
	}
	if (floor(value * 1000.0 + 0.5) < 100000.0) {
		snprintf(out, size, "%6.3f%c", floor(value * 1000.0 + 0.5) / 1000.0,
				*prefixes);
	} else {
		snprintf(out, size, "%6.2f%c",
				fmin(floor(value * 100.0 + 0.5) / 100.0, 999.99), *prefixes);
	}
}

static void check_si(float value, const char *prefixes)
{
	/* A few float rounding errors may tip a value lying on a rounding step. */
	const double tolerance = 4.0 * FLT_EPSILON;
	buffer_t b;
	char expected[32];
	char low[32];
	char high[32];

	prepare(&b);
	util_format_si(b.text, value, prefixes);
	check_guard(&b);
	si_reference(expected, sizeof expected, value, prefixes);
	if (strcmp(b.text, expected) == 0) {
		return;
	}
	si_reference(low, sizeof low, value * (1.0 - tolerance), prefixes);
	si_reference(high, sizeof high, value * (1.0 + tolerance), prefixes);
	if (strcmp(b.text, low) != 0 && strcmp(b.text, high) != 0) {
		expect_text(b.text, expected, value);
	}
}

static void check_si_text(float value, const char *prefixes,
		const char *expected)
{
	buffer_t b;

	prepare(&b);
	util_format_si(b.text, value, prefixes);
	expect_text(b.text, expected, value);
	check_guard(&b);
}

TEST(si_examples_of_the_header)
{
	check_si_text(1234.0f, "pnum", " 1.234n");
	check_si_text(12345.0f, "num", "12.345u");
	check_si_text(123450.0f, " kM", "123.45k");
}

TEST(si_unusual_values)
{
	check_si_text(0.0f, "pnum", " 0.000p");
	check_si_text(-0.0f, "pnum", " 0.000p");
	check_si_text(-1.0f, "pnum", " 0.000p");
	check_si_text(-FLT_MAX, "pnum", " 0.000p");
	check_si_text(-INFINITY, "pnum", " 0.000p");
	check_si_text(NAN, "pnum", " 0.000p");
	check_si_text(-NAN, "pnum", " 0.000p");
	check_si_text(FLT_TRUE_MIN, "pnum", " 0.000p");
	check_si_text(FLT_MIN, "pnum", " 0.000p");
	check_si_text(FLT_MAX, "pnum", "999.99m");
	check_si_text(INFINITY, "pnum", "999.99m");
	check_si_text(1e12f, "pnum", "999.99m");
	check_si_text(5e6f, "p", "999.99p"); /* a single prefix */
	check_si_text(50.0f, " ", "50.000 ");
}

TEST(si_changes_format_after_rounding)
{
	check_si_text(99.999f, "pnum", "99.999p");
	check_si_text(99.9996f, "pnum", "100.00p");
	check_si_text(999.99f, "pnum", "999.99p");
	check_si_text(999.996f, "pnum", " 1.000n");
	check_si_text(1000.0f, "pnum", " 1.000n");
	check_si_text(99999.6f, "pnum", "100.00n");
	check_si_text(999996.0f, "pnum", " 1.000u");
}

/* Every float within 3000 steps of each place where the format changes. */
TEST(si_every_float_around_the_thresholds)
{
	static const float centres[] = { 0.0005f, 0.001f, 1.0f, 9.9995f, 99.9995f,
		100.0f, 999.995f, 999.99f, 1000.0f, 9999.5f, 99999.5f, 1e5f, 999995.0f,
		1e6f, 99999500.0f, 1e8f, 999995000.0f, 1e9f, 1e11f, 999.99e9f, 1e12f };

	for (unsigned i = 0; i < sizeof centres / sizeof centres[0]; i++) {
		float value = centres[i];

		for (int n = 0; n < 3000; n++) {
			value = nextafterf(value, 0.0f);
		}
		for (int n = 0; n < 6000; n++) {
			check_si(value, "pnum");
			check_si(value, " kM");
			value = nextafterf(value, INFINITY);
		}
	}
}

TEST(si_sweep_over_all_magnitudes)
{
	static const char *const prefixes[] = { "pnum", "num", " kM" };

	for (int p = 0; p < 3; p++) {
		for (float value = 1e-6f; value < 1e15f; value *= 1.00007f) {
			check_si(value, prefixes[p]);
		}
	}
}
