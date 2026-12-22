// SPDX-License-Identifier: GPL-2.0-only
#ifndef SPES_RADIO_H
#define SPES_RADIO_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* QMI services over QRTR. Only status requests, no provisioning commands. */
enum service { UIM = 0x0b, NAS = 3, WDS = 1 };
struct radio_state {
    unsigned slots;
    uint8_t card[2];  /* QMI UIM absent / present / error */
    uint8_t registration, packet_attach, connection;
    bool lte;
};

bool decode_status(enum service svc, uint16_t tx, const uint8_t *msg,
                   size_t size, struct radio_state *state);
int radio_status(uint32_t node, struct radio_state *state);
#endif
