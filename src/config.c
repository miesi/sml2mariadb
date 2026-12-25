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
	c->carbon_port = 2003;
	c->carbon_names = 1;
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

/* Return 1 if s is not empty and has only A-Z a-z 0-9 _ and the characters in extra. */
static int valid_chars(const char *s, const char *extra)
{
	if (*s == '\0')
		return 0;
	for (; *s; s++)
		if (!isalnum((unsigned char)*s) && *s != '_' && !strchr(extra, *s))
			return 0;
	return 1;
}

static int valid_table(const char *s)
{
	return valid_chars(s, "");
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
	char *field[4] = { NULL, NULL, NULL, NULL };
	struct channel ch;
	char *p = val;
	long v;
	int i, n = 0;

	/* split into a maximum of 3 fields: OBIS, channel_id, name */
	while (*p && n < 4) {
		while (isspace((unsigned char)*p))
			p++;
		if (*p == '\0')
			break;
		field[n++] = p;
		while (*p && !isspace((unsigned char)*p))
			p++;
		if (*p)
			*p++ = '\0';
	}
	if (n < 2 || n > 3) {
		*why = "use \"channel = <OBIS> <channel_id or -> [name]\"";
		return -1;
	}
	memset(&ch, 0, sizeof(ch));
	if (obis_parse(field[0], ch.obis) != 0) {
		*why = "bad OBIS identifier, use A-B:C.D.E";
		return -1;
	}
	if (strcmp(field[1], "-") == 0) {
		ch.channel_id = -1;
	} else if (parse_long(field[1], 1, 2147483647L, &v) != 0) {
		*why = "bad channel_id";
		return -1;
	} else {
		ch.channel_id = (int)v;
	}
	if (n == 3) {
		if (!valid_chars(field[2], "") || strlen(field[2]) >= sizeof(ch.name)) {
			*why = "bad name, use A-Z a-z 0-9 _ (maximum 31 characters)";
			return -1;
		}
		strcpy(ch.name, field[2]);
	}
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

int config_read(FILE *f, struct config *c, int need_output, char *err, size_t errlen)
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
		} else if (strcmp(key, "carbon_host") == 0) {
			if (copy_str(c->carbon_host, sizeof(c->carbon_host), val))
				why = "bad carbon_host";
		} else if (strcmp(key, "carbon_port") == 0) {
			if (parse_long(val, 1, 65535, &v))
				why = "carbon_port must be 1-65535";
			else
				c->carbon_port = (int)v;
		} else if (strcmp(key, "carbon_prefix") == 0) {
			if (!valid_chars(val, ".-") ||
			    copy_str(c->carbon_prefix, sizeof(c->carbon_prefix), val))
				why = "bad carbon_prefix, use A-Z a-z 0-9 _ . -";
		} else if (strcmp(key, "carbon_interval") == 0) {
			if (parse_long(val, 0, 3600, &v))
				why = "carbon_interval must be 0-3600";
			else
				c->carbon_interval = (int)v;
		} else if (strcmp(key, "carbon_names") == 0) {
			if (strcmp(val, "name") == 0)
				c->carbon_names = 1;
			else if (strcmp(val, "obis") == 0)
				c->carbon_names = 0;
			else
				why = "use name or obis";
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
	if (c->carbon_host[0] && c->carbon_prefix[0] == '\0') {
		snprintf(err, errlen, "carbon_prefix is mandatory with carbon_host");
		return -1;
	}
	if (need_output && c->defaults_file[0] == '\0' && c->carbon_host[0] == '\0') {
		snprintf(err, errlen, "no output: set defaults_file or carbon_host");
		return -1;
	}
	return 0;
}

int config_load(const char *path, struct config *c, int need_output, char *err, size_t errlen)
{
	FILE *f = fopen(path, "r");
	int r;

	if (!f) {
		snprintf(err, errlen, "%s: %s", path, strerror(errno));
		return -1;
	}
	r = config_read(f, c, need_output, err, errlen);
	fclose(f);
	return r;
}

int config_channel(const struct config *c, const unsigned char *obis)
{
	int i;

	for (i = 0; i < c->n_channels; i++)
		if (obis_equal(c->channels[i].obis, obis))
			return i;
	return -1;
}
