#ifndef DECODE_H
#define DECODE_H

#include <stddef.h>
#include "config.h"

struct reading {
	unsigned char obis[OBIS_LEN];
	int channel_id;   /* -1: no database channel */
	int ch;           /* index in config.channels */
	double value;
};

/*
 * Decode an SML file (payload of a frame). Write a maximum of max readings
 * for the configured OBIS identifiers into out. Return the number of readings,
 * or -1 if libsml cannot parse the file.
 */
int decode_payload(unsigned char *payload, size_t len, const struct config *c,
	struct reading *out, int max);

#endif
