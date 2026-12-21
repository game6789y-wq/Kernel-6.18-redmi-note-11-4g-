// SPDX-License-Identifier: GPL-2.0-only
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "spes-fts.h"
struct samples {
	int next;
	int status[3];
	unsigned char data[3][SPES_FRAME];
};

static int fake_read(void *ctx, unsigned char *frame)
{
	struct samples *s = ctx;
	int i = s->next++;

	assert(i < 3);
	memcpy(frame, s->data[i], SPES_FRAME);
	return s->status[i];
}

static void test_recovery(void)
{
	struct samples s = { .status = { -1, 0, 0 } };
	struct spes_point pts[SPES_SLOTS];

	memset(s.data, 255, sizeof(s.data));
	/* Failed transport while idle, even if the buffer looks valid. */
	s.data[0][1] = 0;
	assert(spes_sample(&s, fake_read, 0, pts) == -1 && s.next == 1);

	/* Failed read, malformed report, valid contact in slot 2. */
	s.next = 0;
	s.data[2][1] = 1;
	s.data[2][2] = 0x80;
	s.data[2][3] = 12;
	s.data[2][4] = 0x20;
	s.data[2][5] = 34;
	assert(spes_sample(&s, fake_read, 1, pts) == 4 && s.next == 3);
	assert(pts[2].x == 12 && pts[2].y == 34);

	/* A real release ends retries immediately. */
	s.next = 0;
	s.data[1][1] = 0;
	assert(spes_sample(&s, fake_read, 1, pts) == 0 && s.next == 2);
	s.next = 0;
	s.status[0] = 0;
	assert(spes_sample(&s, fake_read, 1, pts) == 0 && s.next == 1);

	/* Persistent errors must clear previously active contacts. */
	s.next = 0;
	memset(s.data, 255, sizeof(s.data));
	assert(spes_sample(&s, fake_read, 1, pts) == 0 && s.next == 3);
	s.next = 0;
	s.status[0] = s.status[1] = s.status[2] = -1;
	assert(spes_sample(&s, fake_read, 1, pts) == 0 && s.next == 3);
	puts("PASS FT3418 sample recovery");
}


int main(void)
{
	unsigned char b[SPES_FRAME];
	struct spes_point pts[SPES_SLOTS];
	memset(b, 255, sizeof(b));
	assert(spes_decode(b, sizeof(b), pts) < 0);
	b[1] = 0;
	assert(spes_decode(b, sizeof(b), pts) == 0);
	b[1] = 1;
	b[2] = 4; b[3] = 55; b[4] = 0x99; b[5] = 95;
	assert(spes_decode(b, sizeof(b), pts) == 512);
	assert(pts[9].x == 1079 && pts[9].y == 2399);
	b[3]++;
	assert(spes_decode(b, sizeof(b), pts) < 0);
	b[3]--;
	b[5]++;
	assert(spes_decode(b, sizeof(b), pts) < 0);
	b[5]--;
	b[1] = 2;
	memcpy(b + 8, b + 2, 6);
	assert(spes_decode(b, sizeof(b), pts) < 0);
	b[10] = 0x19; b[8] = 0x84;
	assert(spes_decode(b, sizeof(b), pts) == 514);
	b[2] = 0x44; b[1] = 1;
	assert(spes_decode(b, sizeof(b), pts) == 2);
	b[10] = 0xa9;
	assert(spes_decode(b, sizeof(b), pts) < 0);
	b[1] = 10;
	for (int i = 0; i < 10; i++) {
		b[2 + i*6] = 0;
		b[4 + i*6] = i << 4;
	}
	assert(spes_decode(b, sizeof(b), pts) == 1023);
	for (unsigned n = 0; n < sizeof(b); n++)
		assert(spes_decode(b, n, pts) < 0);
	puts("PASS FT3418 frame decoder");
	test_recovery();
}
