/* The host tests' one tool: CHECK(what must be true). */
#ifndef PC_TEST_CHECK_H
#define PC_TEST_CHECK_H

#include <stdio.h>

static int failures, checks;

#define CHECK(cond) \
	do { checks++; if (!(cond)) { failures++; printf("  FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

#define CHECK_DONE(name) \
	do { printf("%s: %d checks, %d failed\n", name, checks, failures); return failures != 0; } while (0)

#endif
