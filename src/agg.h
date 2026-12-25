#ifndef AGG_H
#define AGG_H

#include "config.h"
#include "ring.h"

/* sample.kind for Carbon: the suffix of the path */
enum { AGG_AVG = 0, AGG_MIN = 1, AGG_MAX = 2 };

struct agg_bucket {
	long long start_ms;   /* start of the bucket, a multiple of the interval */
	int n;                /* 0: empty */
	double min, max, sum;
};

/* Average, minimum and maximum for each channel and interval (carbon_interval). */
struct agg {
	long long interval_ms;
	struct agg_bucket b[CONFIG_CHANNELS_MAX];
};

void agg_init(struct agg *a, int interval_s);

/* Add a value. If it is in a later bucket, push the old bucket to r first (3 samples). */
void agg_add(struct agg *a, struct ring *r, int ch, long long ts_ms, double value);

/* Push all buckets that end at or before now_ms (real time) to r. */
void agg_flush(struct agg *a, struct ring *r, long long now_ms);

#endif
