/*
 * utility.c - number formatting without printf
 *
 *  Created on: Mar 7, 2026
 *      Author: nikhi
 */
#include "utility.h"

static uint32_t power_of_ten(uint8_t exponent)
{
	uint32_t result = 1;

	while (exponent-- > 0) {
		result *= 10u;
	}
	return result;
}

void util_format_fixed(char *out, uint32_t value, uint8_t int_digits,
		uint8_t decimals)
{
	uint8_t digits = (uint8_t)(int_digits + decimals);
	uint8_t length = (uint8_t)(digits + (decimals > 0 ? 1 : 0));

	/* 10^10 does not fit in 32 bits, but neither does such a value. */
	if (digits < 10 && value >= power_of_ten(digits)) {
		value = power_of_ten(digits) - 1u;
	}

	out[length] = '\0';
	for (uint8_t pos = length; pos-- > 0;) {
		if (decimals > 0 && pos == int_digits) {
			out[pos] = '.';
		} else {
			out[pos] = (char)('0' + value % 10u);
			value /= 10u;
		}
	}
}

void util_blank_leading_zeros(char *text)
{
	while (text[0] == '0' && text[1] >= '0' && text[1] <= '9') {
		*text++ = ' ';
	}
}

void util_format_si(char *out, float value, const char *prefixes)
{
	uint8_t int_digits = 2;
	uint8_t decimals = 3;
	float scale = 1000.0f;

	if (!(value > 0.0f)) { /* also catches NaN */
		value = 0.0f;
	}
	/* The limits sit half a digit low so that rounding cannot overflow. */
	while (value >= 999.995f && prefixes[1] != '\0') {
		value /= 1000.0f;
		prefixes++;
	}
	if (value >= 99.9995f) {
		int_digits = 3;
		decimals = 2;
		scale = 100.0f;
	}
	if (value > 999.99f) { /* beyond the last prefix */
		value = 999.99f;
	}

	util_format_fixed(out, (uint32_t)(value * scale + 0.5f), int_digits,
			decimals);
	util_blank_leading_zeros(out);
	out[6] = *prefixes;
	out[7] = '\0';
}
