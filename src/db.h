#ifndef DB_H
#define DB_H

#include <mysql.h>
#include "config.h"
#include "ring.h"

#define DB_BATCH 1000
#define DB_TIMEOUT 10
#define DB_BACKOFF_MAX 60

struct db {
	const struct config *c;
	MYSQL *conn;
	MYSQL_STMT *stmt;
	MYSQL_BIND bind[3];
	long long b_ts;
	int b_channel;
	double b_value;
	long long next_try_ms;   /* monotonic time */
	int backoff_s;
};

void db_init(struct db *d, const struct config *c);

/*
 * Write all values of the buffer. Return the number of values written,
 * 0 if the time for the next try is not reached, or -1 on error.
 * On error, the values stay in the buffer.
 */
long db_flush(struct db *d, struct ring *r, long long now_ms);

void db_close(struct db *d);

#endif
