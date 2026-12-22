// SPDX-License-Identifier: GPL-2.0-only
// QMI over AF_QIPCRTR. Message layouts follow libqmi data/qmi-service-{uim,nas,wds}.json.
#include "radio.h"
#include <endian.h>
#include <errno.h>
#include <linux/qrtr.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

static uint16_t status_id(enum service svc)
{
    switch (svc) {
    case UIM: return 0x002f;  /* Get Card Status */
    case NAS: return 0x0024;  /* Get Serving System */
    case WDS: return 0x0022;  /* Get Packet Service Status */
    }
    return 0;
}

static uint16_t le16(const uint8_t *p)
{
    return p[0] | (p[1] << 8);
}

static bool cards(const uint8_t *p, size_t n, struct radio_state *s)
{
    if (n < 9 || p[8] > sizeof(s->card))
        return false;
    s->slots = p[8];  /* four 16-bit application indices precede the count */
    p += 9;
    n -= 9;
    for (unsigned i = 0; i < s->slots; i++) {
        if (n < 6 || p[0] > 2)
            return false;
        s->card[i] = p[0];
        unsigned apps = p[5];
        p += 6;
        n -= 6;
        /* Skip application metadata, variable-length AID and PIN fields.
         * Keep only the card state. Never print identifiers or PIN details. */
        for (unsigned j = 0; j < apps; j++) {
            if (n < 14 || p[6] > n - 14)
                return false;
            size_t len = 14 + p[6];
            p += len;
            n -= len;
        }
    }
    return n == 0;
}

bool decode_status(enum service svc, uint16_t tx, const uint8_t *p,
                   size_t n, struct radio_state *state)
{
    if (!status_id(svc) || n < 7 || p[0] != 2 || le16(p + 1) != tx ||
        le16(p + 3) != status_id(svc) || le16(p + 5) != n - 7)
        return false;
    p += 7;
    n -= 7;
    bool ok = false, found = false;
    struct radio_state next = *state;
    while (n) {
        if (n < 3)
            return false;
        unsigned type = p[0], len = le16(p + 1);
        p += 3;
        n -= 3;
        if (len > n)
            return false;
        if (type == 2) {
            if (ok || len != 4 || le16(p) || le16(p + 2))
                return false;
            ok = true;
        } else if (type == (svc == UIM ? 0x10 : 1)) {
            if (found)
                return false;
            found = true;
            switch (svc) {
            case UIM:
                if (!cards(p, len, &next))
                    return false;
                break;
            case NAS:
                if (len < 5 || p[4] != len - 5)
                    return false;
                next.registration = p[0];
                next.packet_attach = p[2];
                next.lte = memchr(p + 5, 8, p[4]) != NULL;
                break;
            case WDS:
                if (len != 1)
                    return false;
                next.connection = p[0];
                break;
            }
        }
        p += len;
        n -= len;
    }
    if (!ok || !found)
        return false;
    *state = next;
    return true;
}

static int64_t now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static ssize_t receive(int fd, const struct sockaddr_qrtr *peer,
                       void *buf, size_t len, int64_t deadline)
{
    struct pollfd f = { .fd = fd, .events = POLLIN };
    for (;;) {
        int64_t left = deadline - now_ms();
        if (left <= 0)
            return -ETIMEDOUT;
        int rc = poll(&f, 1, left);
        if (rc <= 0)
            return rc ? -errno : -ETIMEDOUT;
        struct sockaddr_qrtr from;
        socklen_t size = sizeof(from);
        ssize_t n = recvfrom(fd, buf, len, MSG_TRUNC | MSG_DONTWAIT,
                             (struct sockaddr *)&from, &size);
        if (n < 0)
            return -errno;
        if (size != sizeof(from) || from.sq_family != AF_QIPCRTR ||
            from.sq_node != peer->sq_node || from.sq_port != peer->sq_port)
            continue;
        return (size_t)n > len ? -EMSGSIZE : n;
    }
}

static int query(uint32_t node, enum service svc, struct radio_state *state)
{
    int fd = socket(AF_QIPCRTR, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return -errno;
    struct sockaddr_qrtr ns;
    socklen_t size = sizeof(ns);
    int rc = getsockname(fd, (struct sockaddr *)&ns, &size);
    if (rc < 0) {
        rc = -errno;
        goto done;
    }
    ns.sq_port = QRTR_PORT_CTRL;
    struct qrtr_ctrl_pkt pkt = {
        .cmd = htole32(QRTR_TYPE_NEW_LOOKUP), .server.service = htole32(svc)
    };
    if (sendto(fd, &pkt, sizeof(pkt), 0, (struct sockaddr *)&ns, size) < 0) {
        rc = -errno;
        goto done;
    }

    int64_t deadline = now_ms() + 2500;
    struct sockaddr_qrtr server = { .sq_family = AF_QIPCRTR, .sq_node = node };
    do {
        ssize_t n = receive(fd, &ns, &pkt, sizeof(pkt), deadline);
        if (n != sizeof(pkt)) {
            rc = n < 0 ? n : -EPROTO;
            goto done;
        }
        if (le32toh(pkt.cmd) != QRTR_TYPE_NEW_SERVER ||
            le32toh(pkt.server.service) != (unsigned)svc ||
            le32toh(pkt.server.node) != node)
            continue;
        server.sq_port = le32toh(pkt.server.port);
    } while (!server.sq_port || server.sq_port == QRTR_PORT_CTRL);

    /* New source port per transaction. QMI on QRTR has no QMUX prefix. */
    uint8_t req[] = { 0, 1, 0, status_id(svc), 0, 0, 0 };
    uint8_t reply[8192];
    if (sendto(fd, req, sizeof(req), 0, (struct sockaddr *)&server, sizeof(server)) < 0) {
        rc = -errno;
        goto done;
    }
    for (;;) {
        ssize_t n = receive(fd, &server, reply, sizeof(reply), deadline);
        if (n < 0) {
            rc = n;
            break;
        }
        if (n >= 7 && reply[0] == 2 && le16(reply + 1) == 1 &&
            le16(reply + 3) == status_id(svc)) {
            rc = decode_status(svc, 1, reply, n, state) ? 0 : -EPROTO;
            break;
        }
    }
done:
    close(fd);
    return rc;
}

int radio_status(uint32_t node, struct radio_state *state)
{
    int uim = query(node, UIM, state);
    int nas = query(node, NAS, state);
    int wds = query(node, WDS, state);
    if (uim)
        fprintf(stderr, "UIM unavailable: %s\n", strerror(-uim));
    if (nas)
        fprintf(stderr, "NAS unavailable: %s\n", strerror(-nas));
    if (wds)
        fprintf(stderr, "WDS unavailable: %s\n", strerror(-wds));
    return uim || nas || wds;
}
