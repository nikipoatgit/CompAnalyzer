/*
 * test.h - tiny test framework. Include it in exactly one .c per executable.
 *
 *   TEST(adds_up) { CHECK_EQ(1 + 1, 2); }
 *
 * Tests register themselves and this header supplies main(). Each test runs in
 * its own process: static variables start fresh, and a crash fails one test.
 * A failed CHECK is reported and the test goes on.
 * "./test_x name" runs only the tests whose name contains "name".
 */
#ifndef TEST_H_
#define TEST_H_

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct test_case {
	const char *name;
	void (*run)(void);
	struct test_case *next;
} test_case_t;

static test_case_t *test_first;
static test_case_t **test_end = &test_first;
static int test_failures; /* of the running test */

#define TEST(id) \
	static void test_run_##id(void); \
	__attribute__((constructor)) static void test_register_##id(void) \
	{ \
		static test_case_t test_case = { #id, test_run_##id, NULL }; \
		*test_end = &test_case; \
		test_end = &test_case.next; \
	} \
	static void test_run_##id(void)

#define TEST_FAIL(...) \
	do { \
		test_failures++; \
		fprintf(stderr, "%s:%d: ", __FILE__, __LINE__); \
		fprintf(stderr, __VA_ARGS__); \
		fputc('\n', stderr); \
	} while (0)

#define CHECK(condition) \
	do { \
		if (!(condition)) { \
			TEST_FAIL("CHECK(%s)", #condition); \
		} \
	} while (0)

/* Integers of any type. */
#define CHECK_EQ(actual, expected) \
	do { \
		long long test_a = (long long)(actual); \
		long long test_e = (long long)(expected); \
		if (test_a != test_e) { \
			TEST_FAIL("%s is %lld, expected %lld (%s)", #actual, test_a, \
					test_e, #expected); \
		} \
	} while (0)

#define CHECK_STR(actual, expected) \
	do { \
		const char *test_a = (actual); \
		const char *test_e = (expected); \
		if (strcmp(test_a, test_e) != 0) { \
			TEST_FAIL("%s is \"%s\", expected \"%s\"", #actual, test_a, \
					test_e); \
		} \
	} while (0)

int main(int argc, char **argv)
{
	int total = 0;
	int failed = 0;

	for (test_case_t *test = test_first; test != NULL; test = test->next) {
		int status = 0;
		pid_t child;

		if (argc > 1 && strstr(test->name, argv[1]) == NULL) {
			continue;
		}
		total++;
		fflush(NULL);
		child = fork();
		if (child == 0) {
			test->run();
			exit(test_failures != 0);
		}
		if (child < 0 || waitpid(child, &status, 0) != child || status != 0) {
			failed++;
			printf("FAIL %s\n", test->name);
		} else {
			printf("ok   %s\n", test->name);
		}
	}
	printf("%d tests, %d failed\n", total, failed);
	return failed != 0 || total == 0;
}

#endif /* TEST_H_ */
