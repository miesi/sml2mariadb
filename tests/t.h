/* Small test helper. Each CHECK counts one test assertion. */
#ifndef T_H
#define T_H

#include <stdio.h>
#include <string.h>
#include <math.h>

extern int t_run;
extern int t_fail;

#define CHECK(cond) do { \
	t_run++; \
	if (!(cond)) { \
		t_fail++; \
		fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
	} \
} while (0)

#define CHECK_INT(a, b) do { \
	long long t_a = (long long)(a), t_b = (long long)(b); \
	t_run++; \
	if (t_a != t_b) { \
		t_fail++; \
		fprintf(stderr, "FAIL %s:%d: %s == %lld, expected %lld\n", \
			__FILE__, __LINE__, #a, t_a, t_b); \
	} \
} while (0)

#define CHECK_DBL(a, b) do { \
	double t_a = (a), t_b = (b); \
	t_run++; \
	if (fabs(t_a - t_b) > 1e-6) { \
		t_fail++; \
		fprintf(stderr, "FAIL %s:%d: %s == %.6f, expected %.6f\n", \
			__FILE__, __LINE__, #a, t_a, t_b); \
	} \
} while (0)

#define CHECK_STR(a, b) do { \
	const char *t_a = (a), *t_b = (b); \
	t_run++; \
	if (strcmp(t_a, t_b) != 0) { \
		t_fail++; \
		fprintf(stderr, "FAIL %s:%d: %s == \"%s\", expected \"%s\"\n", \
			__FILE__, __LINE__, #a, t_a, t_b); \
	} \
} while (0)

/* Read a file of test data. The caller must free the result. */
unsigned char *t_read_file(const char *path, size_t *len);

#endif
