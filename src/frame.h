#ifndef FRAME_H
#define FRAME_H

#include <stddef.h>

/* Maximum length of a frame (escape sequences included). */
#define FRAME_MAX 8192

/* Callback for each correct frame. payload is the SML file without padding. */
typedef void (*frame_cb)(unsigned char *payload, size_t len, void *ctx);

struct frame_parser {
	int state;
	unsigned char window[8];      /* last 8 bytes while the parser finds the start */
	size_t window_len;
	unsigned char raw[FRAME_MAX];  /* frame as received, for the CRC */
	size_t raw_len;
	unsigned char payload[FRAME_MAX];
	size_t payload_len;
	unsigned char blk[4];
	int blk_len;
	unsigned long frames;
	unsigned long crc_errors;
	unsigned long too_long;
	unsigned long bad_escape;
};

void frame_init(struct frame_parser *p);

/* Give bytes to the parser. Return the number of correct frames in these bytes. */
int frame_feed(struct frame_parser *p, const unsigned char *buf, size_t len,
	frame_cb cb, void *ctx);

#endif
