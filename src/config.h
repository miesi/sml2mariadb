#ifndef CONFIG_H
#define CONFIG_H

#include <stdio.h>
#include "obis.h"

#define CONFIG_PATH_MAX 256
#define CONFIG_NAME_MAX 64
#define CONFIG_CHANNELS_MAX 32
#define CHANNEL_NAME_MAX 32
#define CARBON_PREFIX_MAX 128

struct channel {
	unsigned char obis[OBIS_LEN];
	int channel_id;                 /* -1: no database ("-") */
	char name[CHANNEL_NAME_MAX];    /* Carbon name, can be empty */
};

struct config {
	char device[CONFIG_PATH_MAX];
	int baud;
	char defaults_file[CONFIG_PATH_MAX];
	char defaults_group[CONFIG_NAME_MAX];
	char table[CONFIG_NAME_MAX];
	struct channel channels[CONFIG_CHANNELS_MAX];
	int n_channels;
	int flush_interval;
	int read_timeout;
	long buffer_max;
	int clock_check;       /* 1: ntp, 0: none */
	char carbon_host[CONFIG_PATH_MAX];  /* empty: no Carbon */
	int carbon_port;
	char carbon_prefix[CARBON_PREFIX_MAX];
	int carbon_names;      /* 1: name, 0: obis */
	int carbon_interval;   /* 0: each value, N: average, _min, _max for N seconds */
};

/* Set all defaults. */
void config_defaults(struct config *c);

/*
 * Read the configuration from a stream. Return 0 if correct.
 * If not correct, return -1 and write a message with the line number into err.
 * need_output = 1: defaults_file or carbon_host is mandatory (not in a dry run).
 */
int config_read(FILE *f, struct config *c, int need_output, char *err, size_t errlen);

/* Open the file and call config_read(). */
int config_load(const char *path, struct config *c, int need_output, char *err, size_t errlen);

/* Return the index in c->channels for the OBIS bytes, or -1 if there is no channel. */
int config_channel(const struct config *c, const unsigned char *obis);

#endif
