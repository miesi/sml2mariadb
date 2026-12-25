/*
 * sml2mariadb - read SML telegrams from a serial device and write the values
 * into a MariaDB table. Spec: docs/spec.md
 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "config.h"
#include "db.h"
#include "decode.h"
#include "frame.h"
#include "log.h"
#include "ring.h"
#include "serial.h"

#define REOPEN_MS 5000
#define STOP_FLUSH_MS 10000
#define READINGS_MAX 64

static volatile sig_atomic_t stop;

static void on_signal(int sig)
{
	(void)sig;
	stop = 1;
}

struct state {
	struct config cfg;
	struct ring ring;
	struct frame_parser parser;
	int dry_run;
	int from_file;
	long long file_start_ms;   /* -f: time stamp of frame 0 */
	unsigned long file_frame;
	int clock_bad;             /* 1 while the clock is not synchronized */
	unsigned long not_kept;    /* values not kept because of the clock */
	int lost;                  /* 1 after the device was lost, until a good frame */
	long long last_good_ms;    /* monotonic time of the last correct frame */
	unsigned long dropped_logged;
};

static void on_frame(unsigned char *payload, size_t len, void *ctx)
{
	struct state *st = ctx;
	struct reading r[READINGS_MAX];
	long long ts;
	int n, i;

	st->last_good_ms = now_monotonic_ms();
	if (st->lost) {
		log_msg(LOG_INFO, "%s: correct frame received again", st->cfg.device);
		st->lost = 0;
	}

	if (st->from_file) {
		/* Unique time stamps for each frame, also when the file is read fast. */
		ts = st->file_start_ms + (long long)st->file_frame++;
	} else {
		if (st->cfg.clock_check && !clock_synced()) {
			if (!st->clock_bad)
				log_msg(LOG_WARN, "system clock is not synchronized, values are not kept");
			st->clock_bad = 1;
			st->not_kept++;
			return;
		}
		if (st->clock_bad) {
			log_msg(LOG_INFO, "system clock is synchronized, %lu frames were not kept",
				st->not_kept);
			st->clock_bad = 0;
			st->not_kept = 0;
		}
		ts = now_realtime_ms();
	}

	n = decode_payload(payload, len, &st->cfg, r, READINGS_MAX);
	if (n < 0) {
		log_msg(LOG_WARN, "%s: libsml cannot parse a frame with a correct CRC",
			st->cfg.device);
		return;
	}
	for (i = 0; i < n; i++) {
		struct sample s;

		s.ts_ms = ts;
		s.channel_id = r[i].channel_id;
		s.value = r[i].value;
		if (st->dry_run || log_verbose) {
			char obis[OBIS_STR_MAX];

			obis_format(r[i].obis, obis, sizeof(obis));
			if (st->dry_run)
				printf("%lld %d %s %.4f\n", ts, s.channel_id, obis, s.value);
			else
				log_msg(LOG_DEBUG, "%lld %d %s %.4f", ts, s.channel_id, obis, s.value);
		}
		if (!st->dry_run)
			ring_push(&st->ring, &s);
	}
	if (st->dry_run)
		fflush(stdout);
}

static int open_input(struct state *st)
{
	int fd;

	if (st->from_file) {
		fd = open(st->cfg.device, O_RDONLY);
		if (fd < 0)
			log_msg(LOG_ERROR, "open %s: %s", st->cfg.device, strerror(errno));
		return fd;
	}
	return serial_open(st->cfg.device, st->cfg.baud);
}

static void usage(const char *prog)
{
	fprintf(stderr,
		"usage: %s -c FILE [-n] [-f INPUT [-t MS]] [-v]\n"
		"  -c FILE   configuration file\n"
		"  -n        dry run: write the values to stdout, no database\n"
		"  -f INPUT  read from a file, not from the device, then stop\n"
		"  -t MS     with -f: time stamp of the first frame in ms (for tests)\n"
		"  -v        write more log messages\n"
		"version %s\n", prog, SML2MARIADB_VERSION);
}

static void log_dropped(struct state *st)
{
	if (st->ring.dropped != st->dropped_logged) {
		log_msg(LOG_WARN, "buffer full, %lu values lost",
			st->ring.dropped - st->dropped_logged);
		st->dropped_logged = st->ring.dropped;
	}
}

int main(int argc, char *argv[])
{
	static struct state st;
	struct db db;
	struct sigaction sa;
	const char *cfg_path = NULL, *input = NULL;
	char err[512];
	long long next_flush, next_open = 0, now;
	int fd = -1, opt, rc = 0, eof = 0;
	long long start_ms = 0;

	while ((opt = getopt(argc, argv, "c:nf:t:vh")) != -1) {
		switch (opt) {
		case 'c': cfg_path = optarg; break;
		case 'n': st.dry_run = 1; break;
		case 'f': input = optarg; break;
		case 't': start_ms = strtoll(optarg, NULL, 10); break;
		case 'v': log_verbose = 1; break;
		default: usage(argv[0]); return opt == 'h' ? 0 : 2;
		}
	}
	if (!cfg_path || optind != argc) {
		usage(argv[0]);
		return 2;
	}
	if (config_load(cfg_path, &st.cfg, !st.dry_run, err, sizeof(err)) != 0) {
		log_msg(LOG_ERROR, "%s: %s", cfg_path, err);
		return 2;
	}
	if (input) {
		if (strlen(input) >= sizeof(st.cfg.device)) {
			log_msg(LOG_ERROR, "input path too long");
			return 2;
		}
		strcpy(st.cfg.device, input);
		st.from_file = 1;
		st.file_start_ms = start_ms > 0 ? start_ms : now_realtime_ms();
	}
	if (st.cfg.n_channels == 0)
		log_msg(LOG_WARN, "%s: no channel, no values are kept", cfg_path);
	if (ring_init(&st.ring, (size_t)st.cfg.buffer_max) != 0) {
		log_msg(LOG_ERROR, "no memory for %ld values", st.cfg.buffer_max);
		return 1;
	}

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = on_signal;
	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGINT, &sa, NULL);
	signal(SIGPIPE, SIG_IGN);

	db_init(&db, &st.cfg);
	frame_init(&st.parser);
	log_msg(LOG_INFO, "sml2mariadb %s: device %s, %d channels, table %s%s",
		SML2MARIADB_VERSION, st.cfg.device, st.cfg.n_channels, st.cfg.table,
		st.dry_run ? ", dry run" : "");

	now = now_monotonic_ms();
	next_flush = now + (long long)st.cfg.flush_interval * 1000;
	st.last_good_ms = now;

	while (!stop && !eof) {
		struct pollfd pfd;
		long long wait;
		int n;

		now = now_monotonic_ms();
		if (fd < 0 && now >= next_open) {
			fd = open_input(&st);
			if (fd < 0) {
				if (st.from_file) {
					rc = 1;
					break;
				}
				if (!st.lost)
					log_msg(LOG_WARN, "%s: cannot open, try again each %d s",
						st.cfg.device, REOPEN_MS / 1000);
				st.lost = 1;
				next_open = now + REOPEN_MS;
			} else {
				log_msg(LOG_DEBUG, "%s: open", st.cfg.device);
				frame_init(&st.parser);
				st.last_good_ms = now;
			}
		}

		wait = next_flush - now;
		if (fd < 0 && next_open - now < wait)
			wait = next_open - now;
		if (fd >= 0 && !st.from_file &&
		    st.last_good_ms + st.cfg.read_timeout * 1000LL - now < wait)
			wait = st.last_good_ms + st.cfg.read_timeout * 1000LL - now;
		if (st.from_file)
			wait = 0;
		if (wait < 0)
			wait = 0;

		pfd.fd = fd;
		pfd.events = POLLIN;
		pfd.revents = 0;
		n = poll(&pfd, fd >= 0 ? 1 : 0, (int)wait);
		if (n < 0 && errno != EINTR) {
			log_msg(LOG_ERROR, "poll: %s", strerror(errno));
			rc = 1;
			break;
		}

		if (fd >= 0 && n > 0) {
			int lost = 0;

			if (pfd.revents & POLLIN) {
				unsigned char buf[4096];
				ssize_t r = read(fd, buf, sizeof(buf));

				if (r > 0) {
					frame_feed(&st.parser, buf, (size_t)r, on_frame, &st);
				} else if (r == 0) {
					if (st.from_file)
						eof = 1;
					else
						lost = 1;
				} else if (errno != EAGAIN && errno != EINTR) {
					log_msg(LOG_WARN, "%s: read: %s", st.cfg.device, strerror(errno));
					lost = 1;
				}
			} else if (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) {
				if (st.from_file)
					eof = 1;
				else
					lost = 1;
			}
			if (lost) {
				log_msg(LOG_WARN, "%s: device lost, open again in %d s",
					st.cfg.device, REOPEN_MS / 1000);
				st.lost = 1;
			}
			if (lost || eof) {
				close(fd);
				fd = -1;
				next_open = now_monotonic_ms() + REOPEN_MS;
			}
		}

		now = now_monotonic_ms();
		if (fd >= 0 && !st.from_file &&
		    now - st.last_good_ms >= st.cfg.read_timeout * 1000LL) {
			log_msg(LOG_WARN, "%s: no correct frame for %d s, open again",
				st.cfg.device, st.cfg.read_timeout);
			st.lost = 1;
			close(fd);
			fd = -1;
			next_open = now + REOPEN_MS;
		}
		if (now >= next_flush) {
			log_dropped(&st);
			if (!st.dry_run && db_flush(&db, &st.ring, now) > 0)
				log_msg(LOG_DEBUG, "database: buffer written");
			next_flush = now + (long long)st.cfg.flush_interval * 1000;
		}
	}

	if (fd >= 0)
		close(fd);
	if (!st.dry_run) {
		long long end = now_monotonic_ms() + STOP_FLUSH_MS;

		db.next_try_ms = 0;
		log_dropped(&st);
		while (st.ring.len > 0 && now_monotonic_ms() < end) {
			if (db_flush(&db, &st.ring, now_monotonic_ms()) < 0)
				break;
		}
		if (st.ring.len > 0) {
			log_msg(LOG_ERROR, "stop: %lu values not written", (unsigned long)st.ring.len);
			rc = 1;
		}
	}
	db_close(&db);
	ring_free(&st.ring);
	log_msg(LOG_INFO, "stop: %lu frames, %lu CRC errors, %lu too long, %lu bad escape",
		st.parser.frames, st.parser.crc_errors, st.parser.too_long, st.parser.bad_escape);
	return rc;
}
