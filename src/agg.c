/* Carbon interval: average, minimum and maximum (docs/spec.md, "Interval"). */
#include <string.h>
#include "agg.h"

void agg_init(struct agg *a, int interval_s)
{
	memset(a, 0, sizeof(*a));
	a->interval_ms = (long long)interval_s * 1000;
}

static void push_bucket(struct ring *r, int ch, struct agg_bucket *b)
{
	struct sample s;

	if (b->n == 0)
		return;
	memset(&s, 0, sizeof(s));
	s.ts_ms = b->start_ms;
	s.channel_id = -1;
	s.ch = ch;
	s.kind = AGG_AVG;
	s.value = b->sum / b->n;
	ring_push(r, &s);
	s.kind = AGG_MIN;
	s.value = b->min;
	ring_push(r, &s);
	s.kind = AGG_MAX;
	s.value = b->max;
	ring_push(r, &s);
	b->n = 0;
}

void agg_add(struct agg *a, struct ring *r, int ch, long long ts_ms, double value)
{
	struct agg_bucket *b = &a->b[ch];
	long long start = ts_ms - ts_ms % a->interval_ms;

	if (b->n > 0 && start != b->start_ms)
		push_bucket(r, ch, b);
	if (b->n == 0) {
		b->start_ms = start;
		b->min = b->max = value;
		b->sum = 0;
	}
	if (value < b->min)
		b->min = value;
	if (value > b->max)
		b->max = value;
	b->sum += value;
	b->n++;
}

void agg_flush(struct agg *a, struct ring *r, long long now_ms)
{
	int ch;

	for (ch = 0; ch < CONFIG_CHANNELS_MAX; ch++) {
		struct agg_bucket *b = &a->b[ch];

		if (b->n > 0 && now_ms >= b->start_ms + a->interval_ms)
			push_bucket(r, ch, b);
	}
}
