// SPDX-License-Identifier: GPL-2.0-only
// Read-only queries for Linux with a running modem and a known QRTR node.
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
    if (s.registration != 255) {
        const char *reg[] = { "not registered", "registered", "searching", "denied" };
        printf("NAS: %s, LTE %s, packet service %s\n",
               s.registration < 4 ? reg[s.registration] : "registration unknown",
               s.lte ? "listed" : "not listed",
               s.packet_attach == 1 ? "attached" :
               s.packet_attach == 2 ? "detached" : "unknown");
    }
    if (s.connection != 255) {
        const char *link[] = { "unknown", "disconnected", "connected", "suspended",
                               "authenticating" };
        printf("WDS: %s\n", s.connection < 5 ? link[s.connection] : "unknown");
    }
    return rc;
}
