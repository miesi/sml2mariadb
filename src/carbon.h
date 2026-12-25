#ifndef CARBON_H
#define CARBON_H

#include <stddef.h>
#include "config.h"
#include "ring.h"

#define CARBON_BATCH 1000
#define CARBON_TIMEOUT 10
#define CARBON_BACKOFF_MAX 60
#define CARBON_LINE_MAX 256

struct carbon {
	const struct config *c;
	int fd;
	long long next_try_ms;   /* monotonic time */
	int backoff_s;
};

void carbon_init(struct carbon *cb, const struct config *c);

/* Metric path for channel index ch: <prefix>.<name> or <prefix>.obis_A_B_C_D_E */
void carbon_path(const struct config *c, int ch, char *buf, size_t len);

/* One plaintext line: "<path> <value> <seconds>\n". Return the length. */
int carbon_line(const struct config *c, const struct sample *s, char *buf, size_t len);

/*
 * Send all values of the buffer. Return the number of values sent,
 * 0 if the time for the next try is not reached, or -1 on error.
 * On error, the values stay in the buffer.
 */
long carbon_flush(struct carbon *cb, struct ring *r, long long now_ms);

void carbon_close(struct carbon *cb);

#endif
