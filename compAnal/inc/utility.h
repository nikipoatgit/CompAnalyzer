/*
 * utility.h - number formatting without printf
 *
 *  Created on: Mar 7, 2026
 *      Author: nikhi
 */
#ifndef INC_UTILITY_H_
#define INC_UTILITY_H_

#include <stdint.h>

/* Buffer size that is always enough for util_format_fixed(). */
#define UTIL_FORMAT_SIZE 16u

/*
 * Write value as a zero-padded fixed-point number. Examples:
 *   util_format_fixed(s, 6767, 2, 2)  -> "67.67"
 *   util_format_fixed(s, 1100, 1, 3)  -> "1.100"
 *   util_format_fixed(s,  123, 5, 0)  -> "00123"
 * int_digits is 1..9 and decimals 0..4. A value that does not fit saturates
 * to all nines instead of silently dropping its leading digits.
 */
void util_format_fixed(char *out, uint32_t value, uint8_t int_digits,
		uint8_t decimals);

/* "00120" -> "  120", "00.50" -> " 0.50". */
void util_blank_leading_zeros(char *text);

/*
 * Write value with an SI prefix, always 7 characters: " 1.234n", "12.345u",
 * "123.45k". prefixes lists the prefix of value's own unit first and then each
 * following factor of 1000, e.g. "pnum" for a value in pico-units. Use ' ' for
 * "no prefix". Negative values are written as zero.
 */
void util_format_si(char *out, float value, const char *prefixes);

#endif /* INC_UTILITY_H_ */
