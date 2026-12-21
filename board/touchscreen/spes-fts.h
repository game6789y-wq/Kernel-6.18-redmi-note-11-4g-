/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef SPES_FTS_H
#define SPES_FTS_H
#define SPES_SLOTS 10
#define SPES_FRAME (2 + 6 * SPES_SLOTS)

struct spes_point {
	unsigned short x, y;
};

/* Register 0x01 through 0x3e. Return a slot mask or reject the whole frame. */
static inline int spes_decode(const unsigned char *buf, unsigned int len,
			      struct spes_point *points)
{
	unsigned int seen = 0, mask = 0, active = 0, count, i;

	if (len != SPES_FRAME)
		return -1;
	count = buf[1] & 15;
	if (count > SPES_SLOTS)
		return -1;
	for (i = 0; i < SPES_SLOTS; i++) {
		const unsigned char *p = buf + 2 + 6 * i;
		unsigned int id = p[2] >> 4, event = p[0] >> 6;
		unsigned int x, y;

		if (id == 15)
			break;
		if (id >= SPES_SLOTS || (seen & (1U << id)) || event == 3)
			return -1;
		seen |= 1U << id;
		if (event == 1)
			continue;
		x = ((p[0] & 15) << 8) | p[1];
		y = ((p[2] & 15) << 8) | p[3];
		if (x >= 1080 || y >= 2400)
			return -1;
		points[id].x = x;
		points[id].y = y;
		mask |= 1U << id;
		active++;
	}
	return active == count ? (int)mask : -1;
}

/* Retry a failed sample only while a contact might be stuck. */
#define SPES_ATTEMPTS 3
static inline int spes_sample(void *ctx, int (*read_frame)(void *, unsigned char *),
			      int active, struct spes_point *points)
{
	unsigned char frame[SPES_FRAME];
	unsigned int attempt;
	int mask;

	for (attempt = 0; attempt < SPES_ATTEMPTS; attempt++) {
		if (!read_frame(ctx, frame)) {
			mask = spes_decode(frame, sizeof(frame), points);
			if (mask >= 0)
				return mask;
		}
		if (!active)
			return -1;
	}
	/* An empty frame releases all slots via INPUT_MT_DROP_UNUSED. */
	return 0;
}
#endif
