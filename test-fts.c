// SPDX-License-Identifier: GPL-2.0-only
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "spes-fts.h"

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
}
