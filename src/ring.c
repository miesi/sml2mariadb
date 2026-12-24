#include <stdlib.h>
#include "ring.h"

int ring_init(struct ring *r, size_t cap)
{
	r->v = calloc(cap, sizeof(*r->v));
	r->cap = cap;
	r->head = 0;
	r->len = 0;
	r->dropped = 0;
	return r->v ? 0 : -1;
}

void ring_free(struct ring *r)
{
	free(r->v);
	r->v = NULL;
	r->cap = r->len = r->head = 0;
}

void ring_push(struct ring *r, const struct sample *s)
{
	if (r->len == r->cap) {
		r->head = (r->head + 1) % r->cap;
		r->len--;
		r->dropped++;
	}
	r->v[(r->head + r->len) % r->cap] = *s;
	r->len++;
}

const struct sample *ring_at(const struct ring *r, size_t i)
{
	return &r->v[(r->head + i) % r->cap];
}

void ring_pop(struct ring *r, size_t n)
{
	if (n > r->len)
		n = r->len;
	r->head = (r->head + n) % r->cap;
	r->len -= n;
}
