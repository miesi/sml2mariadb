#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"

void config_defaults(struct config *c)
{
	memset(c, 0, sizeof(*c));
	c->baud = 9600;
	snprintf(c->defaults_group, sizeof(c->defaults_group), "sml2mariadb");
	snprintf(c->table, sizeof(c->table), "data");
	c->flush_interval = 10;
	c->read_timeout = 30;
	c->buffer_max = 100000;
	c->clock_check = 1;
}

static char *trim(char *s)
{
	char *e;

	while (isspace((unsigned char)*s))
		s++;
	e = s + strlen(s);
	while (e > s && isspace((unsigned char)e[-1]))
		*--e = '\0';
	return s;
}

/* Parse a decimal number in [min, max]. Return 0 if correct. */
static int parse_long(const char *s, long min, long max, long *out)
{
	char *end;
	long v;

	if (*s == '\0')
		return -1;
	errno = 0;
	v = strtol(s, &end, 10);
	if (errno || *end != '\0' || v < min || v > max)
		return -1;
	*out = v;
	return 0;
}

static int copy_str(char *dst, size_t len, const char *src)
{
	if (*src == '\0' || strlen(src) >= len)
		return -1;
	memcpy(dst, src, strlen(src) + 1);
	return 0;
}

static int valid_table(const char *s)
{
	if (*s == '\0')
		return 0;
	for (; *s; s++)
		if (!isalnum((unsigned char)*s) && *s != '_')
			return 0;
	return 1;
}

static int valid_baud(long b)
{
	static const long ok[] = { 2400, 4800, 9600, 19200, 38400, 57600, 115200 };
	size_t i;

	for (i = 0; i < sizeof(ok) / sizeof(ok[0]); i++)
		if (b == ok[i])
			return 1;
	return 0;
}

static int parse_channel(struct config *c, char *val, const char **why)
{
	char *obis = val, *id;
	struct channel ch;
	long v;
	int i;

	id = val;
	while (*id && !isspace((unsigned char)*id))
		id++;
	if (*id == '\0') {
		*why = "use \"channel = <OBIS> <channel_id>\"";
		return -1;
	}
	*id++ = '\0';
	id = trim(id);
	if (obis_parse(obis, ch.obis) != 0) {
		*why = "bad OBIS identifier, use A-B:C.D.E";
		return -1;
	}
	if (parse_long(id, 1, 2147483647L, &v) != 0) {
		*why = "bad channel_id";
		return -1;
	}
	ch.channel_id = (int)v;
	for (i = 0; i < c->n_channels; i++)
		if (obis_equal(c->channels[i].obis, ch.obis)) {
			*why = "duplicate OBIS identifier";
			return -1;
		}
	if (c->n_channels >= CONFIG_CHANNELS_MAX) {
		*why = "too many channels";
		return -1;
	}
	c->channels[c->n_channels++] = ch;
	return 0;
}

int config_read(FILE *f, struct config *c, int need_db, char *err, size_t errlen)
{
	char line[1024];
	int lineno = 0;

	config_defaults(c);
	err[0] = '\0';
	while (fgets(line, sizeof(line), f)) {
		char *key, *val, *eq;
		const char *why = NULL;
		long v;

		lineno++;
		key = trim(line);
		if (*key == '\0' || *key == '#')
			continue;
		eq = strchr(key, '=');
		if (!eq) {
			snprintf(err, errlen, "line %d: use \"key = value\"", lineno);
			return -1;
		}
		*eq = '\0';
		key = trim(key);
		val = trim(eq + 1);

		if (strcmp(key, "device") == 0) {
			if (copy_str(c->device, sizeof(c->device), val))
				why = "bad device";
		} else if (strcmp(key, "baud") == 0) {
			if (parse_long(val, 1, 1000000, &v) || !valid_baud(v))
				why = "bad baud, use 2400, 4800, 9600, 19200, 38400, 57600 or 115200";
			else
				c->baud = (int)v;
		} else if (strcmp(key, "defaults_file") == 0) {
			if (copy_str(c->defaults_file, sizeof(c->defaults_file), val))
				why = "bad defaults_file";
		} else if (strcmp(key, "defaults_group") == 0) {
			if (copy_str(c->defaults_group, sizeof(c->defaults_group), val))
				why = "bad defaults_group";
		} else if (strcmp(key, "table") == 0) {
			if (!valid_table(val) || copy_str(c->table, sizeof(c->table), val))
				why = "bad table, use A-Z a-z 0-9 _";
		} else if (strcmp(key, "channel") == 0) {
			parse_channel(c, val, &why);
		} else if (strcmp(key, "flush_interval") == 0) {
			if (parse_long(val, 1, 3600, &v))
				why = "flush_interval must be 1-3600";
			else
				c->flush_interval = (int)v;
		} else if (strcmp(key, "read_timeout") == 0) {
			if (parse_long(val, 5, 3600, &v))
				why = "read_timeout must be 5-3600";
			else
				c->read_timeout = (int)v;
		} else if (strcmp(key, "buffer_max") == 0) {
			if (parse_long(val, 100, 10000000, &v))
				why = "buffer_max must be 100-10000000";
			else
				c->buffer_max = v;
		} else if (strcmp(key, "clock_check") == 0) {
			if (strcmp(val, "ntp") == 0)
				c->clock_check = 1;
			else if (strcmp(val, "none") == 0)
				c->clock_check = 0;
			else
				why = "use ntp or none";
		} else {
			why = "unknown key";
		}
		if (why) {
			snprintf(err, errlen, "line %d: %s: %s", lineno, key, why);
			return -1;
		}
	}
	if (c->device[0] == '\0') {
		snprintf(err, errlen, "device is mandatory");
		return -1;
	}
	if (need_db && c->defaults_file[0] == '\0') {
		snprintf(err, errlen, "defaults_file is mandatory");
		return -1;
	}
	return 0;
}

int config_load(const char *path, struct config *c, int need_db, char *err, size_t errlen)
{
	FILE *f = fopen(path, "r");
	int r;

	if (!f) {
		snprintf(err, errlen, "%s: %s", path, strerror(errno));
		return -1;
	}
	r = config_read(f, c, need_db, err, errlen);
	fclose(f);
	return r;
}

int config_channel(const struct config *c, const unsigned char *obis)
{
	int i;

	for (i = 0; i < c->n_channels; i++)
		if (obis_equal(c->channels[i].obis, obis))
			return c->channels[i].channel_id;
	return -1;
}
