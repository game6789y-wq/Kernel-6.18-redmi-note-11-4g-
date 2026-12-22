// SPDX-License-Identifier: GPL-2.0-only
// Optional read-only status utility for Linux with an already running modem.
#include "radio.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    char *end;
    errno = 0;
    unsigned long node = argc == 2 ? strtoul(argv[1], &end, 10) : 0;
    if (argc != 2 || !*argv[1] || *end || errno || node >= UINT32_MAX) {
        fprintf(stderr, "Usage: spes-radio QRTR_MODEM_NODE\n");
        return 2;
    }
    struct radio_state s = { .registration = 255, .connection = 255 };
    int rc = radio_status(node, &s);
    const char *cards[] = { "absent", "present", "error" };
    for (unsigned i = 0; i < s.slots; ++i)
        printf("SIM %u: %s\n", i + 1, cards[s.card[i]]);
    if (s.registration != 255)
        printf("NAS registration=%u LTE=%s PS-attach=%u\n", s.registration,
               s.lte ? "listed" : "not listed", s.packet_attach);
    if (s.connection != 255)
        printf("WDS packet service=%u\n", s.connection);
    return rc;
}
