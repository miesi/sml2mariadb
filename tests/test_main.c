/* Unit tests for sml2mariadb. Run from the top directory: tests/run_tests */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "t.h"
#include "../src/obis.h"
#include "../src/config.h"
#include "../src/frame.h"
#include "../src/ring.h"
#include "../src/decode.h"
#include "../src/timecheck.h"
#include "../src/carbon.h"
#include "../src/agg.h"
#include <signal.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sml/sml_crc16.h>

int t_run;
int t_fail;

#define HOUSE "tests/data/house.bin"
#define PV "tests/data/pv.bin"
#define HOUSE_FRAMES 186
#define PV_FRAMES 68

unsigned char *t_read_file(const char *path, size_t *len)
{
	FILE *f = fopen(path, "rb");
	unsigned char *buf;
	long n;

	if (!f) {
		fprintf(stderr, "cannot open %s\n", path);
		exit(1);
	}
	fseek(f, 0, SEEK_END);
	n = ftell(f);
	fseek(f, 0, SEEK_SET);
	buf = malloc(n > 0 ? n : 1);
	if (!buf || fread(buf, 1, n, f) != (size_t)n) {
		fprintf(stderr, "cannot read %s\n", path);
		exit(1);
	}
	fclose(f);
	*len = n;
	return buf;
}

/* --- config ---------------------------------------------------------- */

static int parse(const char *text, struct config *c, int need_db, char *err)
{
	FILE *f = fmemopen((void *)text, strlen(text), "r");
	int r = config_read(f, c, need_db, err, 256);
	fclose(f);
	return r;
}

static void test_config_ok(void)
{
	struct config c;
	char err[256] = "";
	const char *text =
		"# house meter\n"
		"\n"
		"device = /dev/usb-ir-house\n"
		"defaults_file=/etc/sml2mariadb/my.cnf\n"
		"  channel = 1-0:16.7.0   5  \n"
		"channel = 1-0:1.8.0 3\n"
		"channel = 1-0:2.8.0 4\n";

	CHECK_INT(parse(text, &c, 1, err), 0);
	CHECK_STR(err, "");
	CHECK_STR(c.device, "/dev/usb-ir-house");
	CHECK_STR(c.defaults_file, "/etc/sml2mariadb/my.cnf");
	CHECK_STR(c.defaults_group, "sml2mariadb");
	CHECK_STR(c.table, "data");
	CHECK_INT(c.baud, 9600);
	CHECK_INT(c.flush_interval, 10);
	CHECK_INT(c.read_timeout, 30);
	CHECK_INT(c.buffer_max, 100000);
	CHECK_INT(c.clock_check, 1);
	CHECK_INT(c.n_channels, 3);
	CHECK_INT(c.channels[0].channel_id, 5);
	CHECK_INT(c.channels[0].obis[2], 16);
	CHECK_INT(c.channels[2].channel_id, 4);

	text = "device=/dev/x\nbaud=2400\ndefaults_group=g\ntable=data_sml_test\n"
		"flush_interval=1\nread_timeout=5\nbuffer_max=100\nclock_check=none\n";
	CHECK_INT(parse(text, &c, 0, err), 0);
	CHECK_INT(c.baud, 2400);
	CHECK_STR(c.defaults_group, "g");
	CHECK_STR(c.table, "data_sml_test");
	CHECK_INT(c.flush_interval, 1);
	CHECK_INT(c.read_timeout, 5);
	CHECK_INT(c.buffer_max, 100);
	CHECK_INT(c.clock_check, 0);
}

static void expect_error(const char *text, int need_db, const char *part)
{
	struct config c;
	char err[256] = "";

	CHECK_INT(parse(text, &c, need_db, err), -1);
	if (!strstr(err, part)) {
		t_fail++;
		fprintf(stderr, "FAIL error \"%s\" does not contain \"%s\"\n", err, part);
	}
	t_run++;
}

static void test_config_errors(void)
{
	expect_error("baud=9600\n", 0, "device");
	expect_error("device=/dev/x\n", 1, "output");
	expect_error("device=/dev/x\nchannel=1-0:16.7 5\n", 0, "line 2");
	expect_error("device=/dev/x\nchannel=1-0:16.7.0 abc\n", 0, "line 2");
	expect_error("device=/dev/x\nchannel=1-0:16.7.0 0\n", 0, "line 2");
	expect_error("device=/dev/x\nchannel=1-0:16.7.0\n", 0, "line 2");
	expect_error("device=/dev/x\nchannel=1-0:16.7.0 5\nchannel=1-0:16.7.0 6\n", 0, "line 3");
	expect_error("device=/dev/x\ncolour=red\n", 0, "line 2");
	expect_error("device=/dev/x\nbaud=1234\n", 0, "line 2");
	expect_error("device=/dev/x\nflush_interval=0\n", 0, "line 2");
	expect_error("device=/dev/x\nread_timeout=4\n", 0, "line 2");
	expect_error("device=/dev/x\nbuffer_max=99\n", 0, "line 2");
	expect_error("device=/dev/x\ntable=data;drop\n", 0, "line 2");
	expect_error("device=/dev/x\nno equal sign\n", 0, "line 2");
	expect_error("device=/dev/x\nclock_check=maybe\n", 0, "line 2");
}

/* --- obis ------------------------------------------------------------ */

static void test_obis(void)
{
	unsigned char b[OBIS_LEN];
	unsigned char six_a[6] = { 1, 0, 16, 7, 0, 255 };
	unsigned char six_b[6] = { 1, 0, 16, 7, 0, 1 };
	char s[OBIS_STR_MAX];

	CHECK_INT(obis_parse("1-0:16.7.0", b), 0);
	CHECK(b[0] == 1 && b[1] == 0 && b[2] == 16 && b[3] == 7 && b[4] == 0);
	CHECK_INT(obis_parse("129-129:199.130.3", b), 0);
	CHECK_INT(b[0], 129);
	obis_format(b, s, sizeof(s));
	CHECK_STR(s, "129-129:199.130.3");
	CHECK_INT(obis_parse("1-0:16.7", b), -1);
	CHECK_INT(obis_parse("1-0:16.7.0.1", b), -1);
	CHECK_INT(obis_parse("1-0:256.7.0", b), -1);
	CHECK_INT(obis_parse("1-0:16.7.0x", b), -1);
	CHECK_INT(obis_parse("", b), -1);
	CHECK(obis_equal(six_a, six_b));
	six_b[4] = 1;
	CHECK(!obis_equal(six_a, six_b));
}

/* --- frame parser ---------------------------------------------------- */

struct collect {
	int n;
	size_t first_len;
	unsigned char first[FRAME_MAX];
	size_t total;
};

static void collect_cb(unsigned char *payload, size_t len, void *ctx)
{
	struct collect *c = ctx;

	if (c->n == 0) {
		memcpy(c->first, payload, len);
		c->first_len = len;
	}
	c->n++;
	c->total += len;
}

static void feed_in_pieces(const unsigned char *buf, size_t len, size_t piece,
	struct frame_parser *p, struct collect *c)
{
	size_t i;

	frame_init(p);
	memset(c, 0, sizeof(*c));
	for (i = 0; i < len; i += piece)
		frame_feed(p, buf + i, (len - i < piece) ? len - i : piece, collect_cb, c);
}

static void test_frame_recorded(void)
{
	static struct frame_parser p;
	static struct collect c, c1;
	size_t len, pvlen;
	unsigned char *buf = t_read_file(HOUSE, &len);
	unsigned char *pv = t_read_file(PV, &pvlen);
	size_t pieces[] = { 1, 3, 1000, 1 << 20 };
	size_t i;

	/* test 4 */
	feed_in_pieces(buf, len, len, &p, &c);
	CHECK_INT(c.n, HOUSE_FRAMES);
	CHECK_INT(p.crc_errors, 0);
	CHECK_INT(p.frames, HOUSE_FRAMES);
	feed_in_pieces(pv, pvlen, pvlen, &p, &c1);
	CHECK_INT(c1.n, PV_FRAMES);
	CHECK_INT(p.crc_errors, 0);

	/* test 5 */
	feed_in_pieces(buf, len, len, &p, &c1);
	for (i = 0; i < sizeof(pieces) / sizeof(pieces[0]); i++) {
		feed_in_pieces(buf, len, pieces[i], &p, &c);
		CHECK_INT(c.n, HOUSE_FRAMES);
		CHECK_INT(c.total, c1.total);
		CHECK_INT(c.first_len, c1.first_len);
		CHECK(memcmp(c.first, c1.first, c.first_len) == 0);
	}
	/* The payload is the SML file: without start, end and padding. */
	CHECK_INT(c1.first_len, 396 - 16 - buf[396 - 3]);
	CHECK(memcmp(c1.first, buf + 8, c1.first_len) == 0);
	free(buf);
	free(pv);
}

static void test_frame_garbage(void)
{
	static struct frame_parser p;
	static struct collect c;
	size_t len, i;
	unsigned char *buf = t_read_file(HOUSE, &len);
	unsigned char *g = malloc(len + 1003);

	/* test 6: random bytes and a part of a start sequence */
	srand(1);
	for (i = 0; i < 1000; i++)
		g[i] = (unsigned char)(rand() & 0xff);
	g[997] = 0x1b; g[998] = 0x1b; g[999] = 0x1b;
	memcpy(g + 1000, buf, len);
	feed_in_pieces(g, len + 1000, 7, &p, &c);
	CHECK_INT(c.n, HOUSE_FRAMES);

	/* test 7: one changed byte in frame 1 gives a CRC error, frame 2 is correct */
	memcpy(g, buf, len);
	g[100] ^= 0x01;
	feed_in_pieces(g, len, len, &p, &c);
	CHECK_INT(c.n, HOUSE_FRAMES - 1);
	CHECK_INT(p.crc_errors, 1);
	free(g);
	free(buf);
}

/* Make a frame with a correct CRC from a payload. Return the length. */
static size_t make_frame(const unsigned char *payload, size_t plen, unsigned char *out)
{
	static const unsigned char esc[4] = { 0x1b, 0x1b, 0x1b, 0x1b };
	size_t n = 0, i;
	int pad = (4 - plen % 4) % 4;
	unsigned short crc;

	memcpy(out, esc, 4);
	memset(out + 4, 0x01, 4);
	n = 8;
	for (i = 0; i < plen; i += 4) {
		if (i + 4 <= plen && memcmp(payload + i, esc, 4) == 0) {
			memcpy(out + n, esc, 4);
			n += 4;
		}
		memcpy(out + n, payload + i, (plen - i < 4) ? plen - i : 4);
		n += (plen - i < 4) ? plen - i : 4;
	}
	memset(out + n, 0, pad);
	n += pad;
	memcpy(out + n, esc, 4);
	n += 4;
	out[n++] = 0x1a;
	out[n++] = (unsigned char)pad;
	crc = sml_crc16_calculate(out, (int)n);
	out[n++] = (unsigned char)(crc >> 8);
	out[n++] = (unsigned char)(crc & 0xff);
	return n;
}

static void test_frame_escape(void)
{
	static struct frame_parser p;
	static struct collect c;
	unsigned char payload[14] = { 0x76, 0x05, 0x1b, 0x1b,
		0x1b, 0x1b, 0x1b, 0x1b, 0x1b, 0x1b, 0x01, 0x02, 0x03, 0x04 };
	static unsigned char fr[FRAME_MAX * 2];
	size_t n;

	/* test 8: the payload has 1b1b1b1b at offset 4. The frame has it twice. */
	n = make_frame(payload, sizeof(payload), fr);
	CHECK_INT(n, 8 + 16 + 4 + 8);
	feed_in_pieces(fr, n, 1, &p, &c);
	CHECK_INT(c.n, 1);
	CHECK_INT(c.first_len, sizeof(payload));
	CHECK(memcmp(c.first, payload, sizeof(payload)) == 0);

	/* test 9: a frame longer than FRAME_MAX is ignored, the next frame is correct */
	{
		static unsigned char big[FRAME_MAX + 100];
		size_t m;

		memset(big, 0x42, sizeof(big));
		m = make_frame(big, sizeof(big), fr);
		m += make_frame(payload, sizeof(payload), fr + m);
		feed_in_pieces(fr, m, 1000, &p, &c);
		CHECK_INT(c.n, 1);
		CHECK_INT(c.first_len, sizeof(payload));
		CHECK_INT(p.too_long, 1);
	}
}

/* --- decoder --------------------------------------------------------- */

static void test_decode(void)
{
	static struct frame_parser p;
	static struct collect c;
	struct config cfg;
	struct reading r[16];
	size_t len;
	unsigned char *buf = t_read_file(HOUSE, &len);
	int n;

	config_defaults(&cfg);
	obis_parse("1-0:16.7.0", cfg.channels[0].obis);
	cfg.channels[0].channel_id = 5;
	obis_parse("1-0:1.8.0", cfg.channels[1].obis);
	cfg.channels[1].channel_id = 3;
	obis_parse("1-0:2.8.0", cfg.channels[2].obis);
	cfg.channels[2].channel_id = 4;
	cfg.n_channels = 3;

	feed_in_pieces(buf, len, len, &p, &c);

	/* test 10: values from examples/sml_server of libsml for the same frame */
	n = decode_payload(c.first, c.first_len, &cfg, r, 16);
	CHECK_INT(n, 3);
	CHECK_INT(r[0].channel_id, 3);
	CHECK_DBL(r[0].value, 64196968.3);
	CHECK_INT(r[1].channel_id, 4);
	CHECK_DBL(r[1].value, 125006928.2);
	CHECK_INT(r[2].channel_id, 5);
	CHECK_DBL(r[2].value, 664.9);
	/* exact: the same double as vzlogger writes (no 664.9000000000001) */
	CHECK(r[0].value == 64196968.3);
	CHECK(r[2].value == 664.9);

	/* test 11: no configured OBIS gives no values */
	cfg.n_channels = 0;
	CHECK_INT(decode_payload(c.first, c.first_len, &cfg, r, 16), 0);

	/* max limits the result */
	cfg.n_channels = 3;
	CHECK_INT(decode_payload(c.first, c.first_len, &cfg, r, 2), 2);

	/* bad data gives -1, no crash */
	memset(c.first, 0xff, 64);
	CHECK_INT(decode_payload(c.first, 64, &cfg, r, 16), -1);
	free(buf);
}

/* --- ring buffer ----------------------------------------------------- */

static void test_ring(void)
{
	struct ring r;
	struct sample s = { 0, 1, 0.0, 0, 0 };
	int i;

	CHECK_INT(ring_init(&r, 3), 0);
	CHECK_INT(r.len, 0);
	for (i = 1; i <= 2; i++) {
		s.ts_ms = i;
		ring_push(&r, &s);
	}
	CHECK_INT(r.len, 2);
	CHECK_INT(ring_at(&r, 0)->ts_ms, 1);
	CHECK_INT(ring_at(&r, 1)->ts_ms, 2);
	for (i = 3; i <= 5; i++) {
		s.ts_ms = i;
		ring_push(&r, &s);
	}
	CHECK_INT(r.len, 3);
	CHECK_INT(r.dropped, 2);
	CHECK_INT(ring_at(&r, 0)->ts_ms, 3);
	CHECK_INT(ring_at(&r, 2)->ts_ms, 5);
	ring_pop(&r, 2);
	CHECK_INT(r.len, 1);
	CHECK_INT(ring_at(&r, 0)->ts_ms, 5);
	s.ts_ms = 6;
	ring_push(&r, &s);
	CHECK_INT(ring_at(&r, 1)->ts_ms, 6);
	ring_pop(&r, 10);
	CHECK_INT(r.len, 0);
	ring_free(&r);
}

/* --- time check (test 13) ------------------------------------------- */

static void test_timecheck(void)
{
	long long build = 1798156800LL;   /* 2026-12-25 00:00 UTC */

	CHECK(!time_plausible(0, build));
	CHECK(!time_plausible(46000, build));             /* 1970, after boot without NTP */
	CHECK(!time_plausible(build * 1000 - 1, build));
	CHECK(time_plausible(build * 1000, build));
	CHECK(time_plausible(build * 1000 + 86400000LL, build));
	CHECK(SML2MARIADB_BUILD_EPOCH > 1798156800LL - 86400 * 365);
}

/* --- config for carbon (test 14) ------------------------------------ */

static void test_config_carbon(void)
{
	struct config c;
	char err[256] = "";
	const char *text =
		"device = /dev/x\n"
		"carbon_host = 127.0.0.1\n"
		"carbon_prefix = home.meter.house\n"
		"channel = 1-0:16.7.0 5 power_w\n"
		"channel = 1-0:2.8.1 - production_wh\n"
		"channel = 1-0:1.8.0 3\n";

	CHECK_INT(parse(text, &c, 1, err), 0);
	CHECK_STR(err, "");
	CHECK_STR(c.carbon_host, "127.0.0.1");
	CHECK_INT(c.carbon_port, 2003);
	CHECK_STR(c.carbon_prefix, "home.meter.house");
	CHECK_INT(c.carbon_names, 1);
	CHECK_INT(c.channels[0].channel_id, 5);
	CHECK_STR(c.channels[0].name, "power_w");
	CHECK_INT(c.channels[1].channel_id, -1);
	CHECK_STR(c.channels[1].name, "production_wh");
	CHECK_INT(c.channels[2].channel_id, 3);
	CHECK_STR(c.channels[2].name, "");

	expect_error("device=/dev/x\ncarbon_host=h\ncarbon_prefix=a.b\nchannel=1-0:16.7.0 5 bad-name\n", 1, "line 4");
	expect_error("device=/dev/x\ncarbon_host=h\n", 1, "carbon_prefix");
	expect_error("device=/dev/x\ncarbon_host=h\ncarbon_prefix=a b\n", 1, "line 3");
	expect_error("device=/dev/x\ncarbon_host=h\ncarbon_prefix=a\ncarbon_names=x\n", 1, "line 4");
	expect_error("device=/dev/x\ncarbon_host=h\ncarbon_prefix=a\ncarbon_port=0\n", 1, "line 4");
	/* carbon only: no defaults_file is correct */
	CHECK_INT(parse("device=/dev/x\ncarbon_host=h\ncarbon_prefix=a\n", &c, 1, err), 0);
}

/* --- carbon path and send (tests 15, 16, 17) ------------------------- */

static void carbon_cfg(struct config *c)
{
	config_defaults(c);
	snprintf(c->device, sizeof(c->device), "/dev/x");
	snprintf(c->carbon_host, sizeof(c->carbon_host), "127.0.0.1");
	snprintf(c->carbon_prefix, sizeof(c->carbon_prefix), "home.meter.house");
	obis_parse("1-0:16.7.0", c->channels[0].obis);
	c->channels[0].channel_id = 5;
	snprintf(c->channels[0].name, sizeof(c->channels[0].name), "power_w");
	obis_parse("1-0:1.8.0", c->channels[1].obis);
	c->channels[1].channel_id = 3;
	c->n_channels = 2;
}

static void test_carbon_path(void)
{
	struct config c;
	char buf[256];
	struct sample s = { 1798156800123LL, 5, 664.9, 0, 0 };

	carbon_cfg(&c);
	carbon_path(&c, 0, buf, sizeof(buf));
	CHECK_STR(buf, "home.meter.house.power_w");
	carbon_path(&c, 1, buf, sizeof(buf));
	CHECK_STR(buf, "home.meter.house.obis_1_0_1_8_0");
	c.carbon_names = 0;
	carbon_path(&c, 0, buf, sizeof(buf));
	CHECK_STR(buf, "home.meter.house.obis_1_0_16_7_0");
	c.carbon_names = 1;
	carbon_line(&c, &s, buf, sizeof(buf));
	CHECK_STR(buf, "home.meter.house.power_w 664.9 1798156800\n");
	s.ch = 1;
	s.value = 64196968.3;
	carbon_line(&c, &s, buf, sizeof(buf));
	CHECK_STR(buf, "home.meter.house.obis_1_0_1_8_0 64196968.3 1798156800\n");
}

/* Listen on 127.0.0.1 with a free port. Return the socket, write the port. */
static int listen_local(int *port)
{
	struct sockaddr_in a;
	socklen_t len = sizeof(a);
	int fd = socket(AF_INET, SOCK_STREAM, 0);

	memset(&a, 0, sizeof(a));
	a.sin_family = AF_INET;
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	bind(fd, (struct sockaddr *)&a, sizeof(a));
	listen(fd, 1);
	getsockname(fd, (struct sockaddr *)&a, &len);
	*port = ntohs(a.sin_port);
	return fd;
}

static void test_carbon_send(void)
{
	struct config c;
	struct carbon cb;
	struct ring r;
	struct sample s = { 1798156800000LL, 5, 664.9, 0, 0 };
	char got[4096];
	int lfd, port, p[2], i;
	ssize_t n, total = 0;
	pid_t child;

	signal(SIGPIPE, SIG_IGN);
	carbon_cfg(&c);
	ring_init(&r, 100);
	for (i = 0; i < 3; i++) {
		s.ts_ms += 1000;
		ring_push(&r, &s);
	}

	/* test 16: a local server receives the lines */
	lfd = listen_local(&port);
	c.carbon_port = port;
	if (pipe(p) != 0)
		return;
	child = fork();
	if (child == 0) {
		int cfd = accept(lfd, NULL, NULL);
		char b[4096];
		ssize_t k;

		close(p[0]);
		while ((k = read(cfd, b, sizeof(b))) > 0)
			if (write(p[1], b, (size_t)k) != k)
				break;
		_exit(0);
	}
	close(p[1]);
	carbon_init(&cb, &c);
	CHECK_INT(carbon_flush(&cb, &r, 0), 3);
	CHECK_INT(r.len, 0);
	carbon_close(&cb);
	while ((n = read(p[0], got + total, sizeof(got) - 1 - (size_t)total)) > 0)
		total += n;
	got[total] = '\0';
	waitpid(child, NULL, 0);
	close(p[0]);
	CHECK_STR(got,
		"home.meter.house.power_w 664.9 1798156801\n"
		"home.meter.house.power_w 664.9 1798156802\n"
		"home.meter.house.power_w 664.9 1798156803\n");

	/* test 17: no server on the port, the values stay in the buffer */
	close(lfd);
	ring_push(&r, &s);
	carbon_init(&cb, &c);
	CHECK_INT(carbon_flush(&cb, &r, 0), -1);
	CHECK_INT(r.len, 1);
	/* next try only after the backoff */
	CHECK_INT(carbon_flush(&cb, &r, 1), 0);
	carbon_close(&cb);
	ring_free(&r);
}

/* --- interval: average, minimum, maximum (tests 18, 19, 20) ------- */

#define T0 1798156800000LL   /* 2026-12-25 00:00:00 UTC, a multiple of 10 s */

static void test_agg(void)
{
	struct agg a;
	struct ring r;
	const struct sample *s;

	ring_init(&r, 100);
	agg_init(&a, 10);

	/* test 18 */
	agg_add(&a, &r, 0, T0 + 1000, 1.0);
	agg_add(&a, &r, 0, T0 + 5000, 3.0);
	agg_add(&a, &r, 1, T0 + 6000, 100.0);
	agg_add(&a, &r, 0, T0 + 9999, 2.0);
	CHECK_INT(r.len, 0);
	agg_add(&a, &r, 0, T0 + 10000, 7.0);
	CHECK_INT(r.len, 3);
	s = ring_at(&r, 0);
	CHECK(s->ch == 0 && s->kind == AGG_AVG && s->ts_ms == T0);
	CHECK_DBL(s->value, 2.0);
	s = ring_at(&r, 1);
	CHECK(s->kind == AGG_MIN && s->ts_ms == T0);
	CHECK_DBL(s->value, 1.0);
	s = ring_at(&r, 2);
	CHECK(s->kind == AGG_MAX && s->ts_ms == T0);
	CHECK_DBL(s->value, 3.0);
	ring_pop(&r, 3);

	/* test 19: channel 1 bucket T0, channel 0 bucket T0+10s */
	agg_flush(&a, &r, T0 + 9999);
	CHECK_INT(r.len, 0);
	agg_flush(&a, &r, T0 + 10000);
	CHECK_INT(r.len, 3);
	s = ring_at(&r, 0);
	CHECK(s->ch == 1 && s->ts_ms == T0);
	CHECK_DBL(s->value, 100.0);
	ring_pop(&r, 3);
	agg_flush(&a, &r, T0 + 20000);
	CHECK_INT(r.len, 3);
	s = ring_at(&r, 0);
	CHECK(s->ch == 0 && s->ts_ms == T0 + 10000);
	CHECK_DBL(s->value, 7.0);
	ring_pop(&r, 3);
	/* the buckets are empty now */
	agg_flush(&a, &r, T0 + 999999);
	CHECK_INT(r.len, 0);
	ring_free(&r);
}

static void test_carbon_suffix(void)
{
	struct config c;
	char buf[256], err[256];
	struct sample s = { T0, 5, 1.5, 0, AGG_MIN };

	carbon_cfg(&c);
	carbon_line(&c, &s, buf, sizeof(buf));
	CHECK_STR(buf, "home.meter.house.power_w_min 1.5 1798156800\n");
	s.kind = AGG_MAX;
	carbon_line(&c, &s, buf, sizeof(buf));
	CHECK_STR(buf, "home.meter.house.power_w_max 1.5 1798156800\n");
	CHECK_INT(parse("device=/dev/x\ncarbon_host=h\ncarbon_prefix=a\ncarbon_interval=10\n", &c, 1, err), 0);
	CHECK_INT(c.carbon_interval, 10);
	expect_error("device=/dev/x\ncarbon_host=h\ncarbon_prefix=a\ncarbon_interval=3601\n", 1, "line 4");
}

int main(void)
{
	test_config_ok();
	test_config_errors();
	test_obis();
	test_frame_recorded();
	test_frame_garbage();
	test_frame_escape();
	test_decode();
	test_ring();
	test_timecheck();
	test_config_carbon();
	test_carbon_path();
	test_carbon_send();
	test_agg();
	test_carbon_suffix();
	printf("%d checks, %d failed\n", t_run, t_fail);
	return t_fail ? 1 : 0;
}
