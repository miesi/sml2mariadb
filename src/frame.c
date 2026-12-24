/*
 * SML transport frame parser (SML version 1).
 *
 *   1b1b1b1b 01010101 <payload> 1b1b1b1b 1a <pad> <crc hi> <crc lo>
 *
 * The parser keeps its state between calls. The data can come in pieces of all sizes.
 */
#include <string.h>
#include <sml/sml_crc16.h>
#include "frame.h"

enum { S_SEARCH, S_BODY, S_ESC };

static const unsigned char ESC[4] = { 0x1b, 0x1b, 0x1b, 0x1b };
static const unsigned char START[8] = { 0x1b, 0x1b, 0x1b, 0x1b, 0x01, 0x01, 0x01, 0x01 };

void frame_init(struct frame_parser *p)
{
	memset(p, 0, sizeof(*p));
	p->state = S_SEARCH;
}

static void start_frame(struct frame_parser *p)
{
	memcpy(p->raw, START, sizeof(START));
	p->raw_len = sizeof(START);
	p->payload_len = 0;
	p->blk_len = 0;
	p->window_len = 0;
	p->state = S_BODY;
}

static void restart(struct frame_parser *p)
{
	p->state = S_SEARCH;
	p->window_len = 0;
	p->blk_len = 0;
}

/* Add bytes to the payload. Return -1 if the frame is too long. */
static int add_payload(struct frame_parser *p, const unsigned char *b)
{
	if (p->payload_len + 4 > FRAME_MAX)
		return -1;
	memcpy(p->payload + p->payload_len, b, 4);
	p->payload_len += 4;
	return 0;
}

/* The block is the end block (1a pad crc crc). Return 1 if the frame is correct. */
static int end_frame(struct frame_parser *p)
{
	unsigned pad = p->blk[1];
	unsigned short got = (unsigned short)((p->blk[2] << 8) | p->blk[3]);
	unsigned short crc = sml_crc16_calculate(p->raw, (int)p->raw_len - 2);

	if (crc != got) {
		p->crc_errors++;
		return 0;
	}
	if (pad > 3 || pad > p->payload_len) {
		p->bad_escape++;
		return 0;
	}
	p->payload_len -= pad;
	return 1;
}

/* One block of 4 bytes is complete. Return 1 if a frame is complete. */
static int block(struct frame_parser *p)
{
	if (p->raw_len + 4 > FRAME_MAX) {
		p->too_long++;
		restart(p);
		return 0;
	}
	memcpy(p->raw + p->raw_len, p->blk, 4);
	p->raw_len += 4;

	if (p->state == S_BODY) {
		if (memcmp(p->blk, ESC, 4) == 0) {
			p->state = S_ESC;
		} else if (add_payload(p, p->blk) != 0) {
			p->too_long++;
			restart(p);
		}
		return 0;
	}

	/* S_ESC: the block after 1b1b1b1b */
	if (memcmp(p->blk, ESC, 4) == 0) {
		p->state = S_BODY;
		if (add_payload(p, ESC) != 0) {
			p->too_long++;
			restart(p);
		}
		return 0;
	}
	if (p->blk[0] == 0x1a) {
		int ok = end_frame(p);

		restart(p);
		return ok;
	}
	if (memcmp(p->blk, START + 4, 4) == 0) {
		/* A new frame starts before the old frame is complete. */
		p->bad_escape++;
		start_frame(p);
		return 0;
	}
	p->bad_escape++;
	restart(p);
	return 0;
}

int frame_feed(struct frame_parser *p, const unsigned char *buf, size_t len,
	frame_cb cb, void *ctx)
{
	int found = 0;
	size_t i;

	for (i = 0; i < len; i++) {
		unsigned char b = buf[i];

		if (p->state == S_SEARCH) {
			if (p->window_len == sizeof(p->window)) {
				memmove(p->window, p->window + 1, sizeof(p->window) - 1);
				p->window_len--;
			}
			p->window[p->window_len++] = b;
			if (p->window_len == sizeof(START) &&
			    memcmp(p->window, START, sizeof(START)) == 0)
				start_frame(p);
			continue;
		}

		p->blk[p->blk_len++] = b;
		if (p->blk_len < 4)
			continue;
		p->blk_len = 0;
		if (block(p)) {
			p->frames++;
			found++;
			if (cb)
				cb(p->payload, p->payload_len, ctx);
		}
	}
	return found;
}
