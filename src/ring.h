#ifndef RING_H
#define RING_H

#include <stddef.h>

struct sample {
	long long ts_ms;
	int channel_id;
	double value;
	int ch;        /* index in config.channels (Carbon path) */
	int kind;      /* Carbon suffix: 0 none (average), 1 _min, 2 _max */
};

struct ring {
	struct sample *v;
	size_t cap;
	size_t head;   /* index of the oldest value */
	size_t len;
	unsigned long dropped;  /* values removed because the buffer was full */
};

/* Return 0 if correct, -1 if there is no memory. */
int ring_init(struct ring *r, size_t cap);
void ring_free(struct ring *r);

/* Add a value. If the buffer is full, remove the oldest value and count it. */
void ring_push(struct ring *r, const struct sample *s);

/* Value i from the oldest value (i < len). */
const struct sample *ring_at(const struct ring *r, size_t i);

/* Remove the n oldest values. */
void ring_pop(struct ring *r, size_t n);

#endif
