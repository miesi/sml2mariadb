#include <stdio.h>
#include <string.h>
#include "db.h"
#include "log.h"

void db_init(struct db *d, const struct config *c)
{
	memset(d, 0, sizeof(*d));
	d->c = c;
}

void db_close(struct db *d)
{
	if (d->stmt)
		mysql_stmt_close(d->stmt);
	if (d->conn)
		mysql_close(d->conn);
	d->stmt = NULL;
	d->conn = NULL;
}

static int fail(struct db *d, const char *what, const char *msg, long long now_ms)
{
	log_msg(LOG_ERROR, "database: %s: %s", what, msg);
	if (d->conn)
		mysql_rollback(d->conn);
	db_close(d);
	d->backoff_s = d->backoff_s ? d->backoff_s * 2 : d->c->flush_interval;
	if (d->backoff_s > DB_BACKOFF_MAX)
		d->backoff_s = DB_BACKOFF_MAX;
	d->next_try_ms = now_ms + (long long)d->backoff_s * 1000;
	return -1;
}

static int db_connect(struct db *d, long long now_ms)
{
	unsigned int timeout = DB_TIMEOUT;
	char sql[256];

	d->conn = mysql_init(NULL);
	if (!d->conn)
		return fail(d, "mysql_init", "no memory", now_ms);
	mysql_options(d->conn, MYSQL_READ_DEFAULT_FILE, d->c->defaults_file);
	mysql_options(d->conn, MYSQL_READ_DEFAULT_GROUP, d->c->defaults_group);
	mysql_options(d->conn, MYSQL_OPT_CONNECT_TIMEOUT, &timeout);
	mysql_options(d->conn, MYSQL_OPT_READ_TIMEOUT, &timeout);
	mysql_options(d->conn, MYSQL_OPT_WRITE_TIMEOUT, &timeout);
	if (!mysql_real_connect(d->conn, NULL, NULL, NULL, NULL, 0, NULL, 0))
		return fail(d, "connect", mysql_error(d->conn), now_ms);
	if (mysql_autocommit(d->conn, 0))
		return fail(d, "autocommit", mysql_error(d->conn), now_ms);

	snprintf(sql, sizeof(sql),
		"INSERT INTO `%s` (`timestamp`, `channel_id`, `value`) VALUES (?, ?, ?) "
		"ON DUPLICATE KEY UPDATE `value` = VALUES(`value`)", d->c->table);
	d->stmt = mysql_stmt_init(d->conn);
	if (!d->stmt)
		return fail(d, "mysql_stmt_init", mysql_error(d->conn), now_ms);
	if (mysql_stmt_prepare(d->stmt, sql, strlen(sql)))
		return fail(d, "prepare", mysql_stmt_error(d->stmt), now_ms);

	memset(d->bind, 0, sizeof(d->bind));
	d->bind[0].buffer_type = MYSQL_TYPE_LONGLONG;
	d->bind[0].buffer = &d->b_ts;
	d->bind[1].buffer_type = MYSQL_TYPE_LONG;
	d->bind[1].buffer = &d->b_channel;
	d->bind[2].buffer_type = MYSQL_TYPE_DOUBLE;
	d->bind[2].buffer = &d->b_value;
	if (mysql_stmt_bind_param(d->stmt, d->bind))
		return fail(d, "bind", mysql_stmt_error(d->stmt), now_ms);

	log_msg(LOG_INFO, "database: connected to %s, table %s",
		mysql_get_host_info(d->conn), d->c->table);
	return 0;
}

long db_flush(struct db *d, struct ring *r, long long now_ms)
{
	long written = 0;

	if (r->len == 0)
		return 0;
	if (now_ms < d->next_try_ms)
		return 0;
	if (!d->conn && db_connect(d, now_ms) != 0)
		return -1;

	while (r->len > 0) {
		size_t n = r->len < DB_BATCH ? r->len : DB_BATCH;
		size_t i;

		for (i = 0; i < n; i++) {
			const struct sample *s = ring_at(r, i);

			d->b_ts = s->ts_ms;
			d->b_channel = s->channel_id;
			d->b_value = s->value;
			if (mysql_stmt_execute(d->stmt))
				return fail(d, "insert", mysql_stmt_error(d->stmt), now_ms);
		}
		if (mysql_commit(d->conn))
			return fail(d, "commit", mysql_error(d->conn), now_ms);
		ring_pop(r, n);
		written += (long)n;
	}
	d->backoff_s = 0;
	d->next_try_ms = 0;
	return written;
}
