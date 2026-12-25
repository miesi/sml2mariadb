/* Carbon plaintext protocol output (step 2, docs/spec.md). */
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/time.h>
#include "carbon.h"
#include "log.h"

void carbon_init(struct carbon *cb, const struct config *c)
{
	memset(cb, 0, sizeof(*cb));
	cb->c = c;
	cb->fd = -1;
}

void carbon_close(struct carbon *cb)
{
	if (cb->fd >= 0)
		close(cb->fd);
	cb->fd = -1;
}

void carbon_path(const struct config *c, int ch, char *buf, size_t len)
{
	const struct channel *k = &c->channels[ch];

	if (c->carbon_names && k->name[0])
		snprintf(buf, len, "%s.%s", c->carbon_prefix, k->name);
	else
		snprintf(buf, len, "%s.obis_%u_%u_%u_%u_%u", c->carbon_prefix,
			k->obis[0], k->obis[1], k->obis[2], k->obis[3], k->obis[4]);
}

int carbon_line(const struct config *c, const struct sample *s, char *buf, size_t len)
{
	char path[CARBON_LINE_MAX];

	static const char *suffix[] = { "", "_min", "_max" };

	carbon_path(c, s->ch, path, sizeof(path));
	return snprintf(buf, len, "%s%s %.15g %lld\n", path,
		(s->kind >= 0 && s->kind <= 2) ? suffix[s->kind] : "", s->value, s->ts_ms / 1000);
}

static int fail(struct carbon *cb, const char *what, const char *msg, long long now_ms)
{
	log_msg(LOG_ERROR, "carbon: %s: %s", what, msg);
	carbon_close(cb);
	cb->backoff_s = cb->backoff_s ? cb->backoff_s * 2 : cb->c->flush_interval;
	if (cb->backoff_s > CARBON_BACKOFF_MAX)
		cb->backoff_s = CARBON_BACKOFF_MAX;
	cb->next_try_ms = now_ms + (long long)cb->backoff_s * 1000;
	return -1;
}

/* Connect with a timeout. Return 0 or -1 (errno is set). */
static int connect_timeout(int fd, const struct sockaddr *a, socklen_t alen)
{
	struct pollfd p;
	int flags = fcntl(fd, F_GETFL, 0), err = 0;
	socklen_t elen = sizeof(err);

	fcntl(fd, F_SETFL, flags | O_NONBLOCK);
	if (connect(fd, a, alen) != 0) {
		if (errno != EINPROGRESS)
			return -1;
		p.fd = fd;
		p.events = POLLOUT;
		if (poll(&p, 1, CARBON_TIMEOUT * 1000) != 1) {
			errno = ETIMEDOUT;
			return -1;
		}
		if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &elen) != 0 || err) {
			errno = err ? err : errno;
			return -1;
		}
	}
	fcntl(fd, F_SETFL, flags);
	return 0;
}

static int carbon_connect(struct carbon *cb, long long now_ms)
{
	struct addrinfo hints, *res, *ai;
	struct timeval tv = { CARBON_TIMEOUT, 0 };
	char port[16];
	int rc, e = 0;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	snprintf(port, sizeof(port), "%d", cb->c->carbon_port);
	rc = getaddrinfo(cb->c->carbon_host, port, &hints, &res);
	if (rc != 0)
		return fail(cb, cb->c->carbon_host, gai_strerror(rc), now_ms);
	for (ai = res; ai; ai = ai->ai_next) {
		cb->fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
		if (cb->fd < 0) {
			e = errno;
			continue;
		}
		if (connect_timeout(cb->fd, ai->ai_addr, ai->ai_addrlen) == 0)
			break;
		e = errno;
		close(cb->fd);
		cb->fd = -1;
	}
	freeaddrinfo(res);
	if (cb->fd < 0)
		return fail(cb, "connect", strerror(e), now_ms);
	setsockopt(cb->fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
	log_msg(LOG_INFO, "carbon: connected to %s:%d", cb->c->carbon_host, cb->c->carbon_port);
	return 0;
}

static int write_all(int fd, const char *buf, size_t len)
{
	while (len > 0) {
		ssize_t n = write(fd, buf, len);

		if (n < 0) {
			if (errno == EINTR)
				continue;
			return -1;
		}
		buf += n;
		len -= (size_t)n;
	}
	return 0;
}

long carbon_flush(struct carbon *cb, struct ring *r, long long now_ms)
{
	static char block[CARBON_BATCH * CARBON_LINE_MAX];
	long sent = 0;

	if (r->len == 0)
		return 0;
	if (now_ms < cb->next_try_ms)
		return 0;
	if (cb->fd < 0 && carbon_connect(cb, now_ms) != 0)
		return -1;

	while (r->len > 0) {
		size_t n = r->len < CARBON_BATCH ? r->len : CARBON_BATCH;
		size_t i, used = 0;

		for (i = 0; i < n; i++) {
			int k = carbon_line(cb->c, ring_at(r, i), block + used, CARBON_LINE_MAX);

			if (k > 0 && k < CARBON_LINE_MAX)
				used += (size_t)k;
		}
		if (write_all(cb->fd, block, used) != 0)
			return fail(cb, "send", strerror(errno), now_ms);
		ring_pop(r, n);
		sent += (long)n;
	}
	cb->backoff_s = 0;
	cb->next_try_ms = 0;
	return sent;
}
