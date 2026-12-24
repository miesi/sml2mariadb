#ifndef OBIS_H
#define OBIS_H

#include <stddef.h>

#define OBIS_LEN 5
#define OBIS_STR_MAX 24

/* Parse "A-B:C.D.E" into 5 bytes. Return 0 if correct, -1 if not correct. */
int obis_parse(const char *s, unsigned char out[OBIS_LEN]);

/* Write the 5 bytes as "A-B:C.D.E". */
void obis_format(const unsigned char obis[OBIS_LEN], char *buf, size_t len);

/* Return 1 if the first 5 bytes are the same. Byte F has no effect. */
int obis_equal(const unsigned char *a, const unsigned char *b);

#endif
