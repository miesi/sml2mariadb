#include <stdio.h>
#include <stdlib.h>
#include "obis.h"

int obis_parse(const char *s, unsigned char out[OBIS_LEN])
{
	static const char sep[OBIS_LEN] = { '-', ':', '.', '.', '\0' };
	int i;

	for (i = 0; i < OBIS_LEN; i++) {
		char *end;
		long v;

		if (*s < '0' || *s > '9')
			return -1;
		v = strtol(s, &end, 10);
		if (v < 0 || v > 255 || *end != sep[i])
			return -1;
		out[i] = (unsigned char)v;
		s = end + 1;
	}
	return 0;
}

void obis_format(const unsigned char obis[OBIS_LEN], char *buf, size_t len)
{
	snprintf(buf, len, "%u-%u:%u.%u.%u", obis[0], obis[1], obis[2], obis[3], obis[4]);
}

int obis_equal(const unsigned char *a, const unsigned char *b)
{
	int i;

	for (i = 0; i < OBIS_LEN; i++)
		if (a[i] != b[i])
			return 0;
	return 1;
}
