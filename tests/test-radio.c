// SPDX-License-Identifier: GPL-2.0-only
// Synthetic QMI status replies. The host test never opens a modem socket.
#include "radio.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define OK 2,4,0, 0,0,0,0
static const uint8_t uim[] = {
    2,1,0,0x2f,0, 47,0, OK, 0x10,37,0,
    0,0,255,255,255,255,255,255, 2,
    1,0,0,0,0,1,  /* one application with a two-byte synthetic AID */
    2,7,0,0,0,0,2,0xaa,0xbb,0,2,3,10,2,3,10,
    0,0,0,0,0,0
};
static const uint8_t nas[] = {
    2,1,0,0x24,0, 17,0, OK, 1,7,0, 1,1,1,2,2,5,8
};
static const uint8_t wds[] = {
    2,1,0,0x22,0, 11,0, OK, 1,1,0, 2
};

#ifndef QEMU_RADIO
int main(void)
{
    struct radio_state s = {0};
    assert(decode_status(UIM, 1, uim, sizeof(uim), &s));
    assert(s.slots == 2 && s.card[0] == 1 && s.card[1] == 0);
    assert(decode_status(NAS, 1, nas, sizeof(nas), &s));
    assert(s.registration == 1 && s.packet_attach == 1 && s.lte);
    assert(decode_status(WDS, 1, wds, sizeof(wds), &s) && s.connection == 2);
    for (size_t i = 0; i < sizeof(uim); ++i)
        assert(!decode_status(UIM, 1, uim, i, &s));
    assert(!decode_status(UIM, 2, uim, sizeof(uim), &s));
    assert(!decode_status(WDS, 1, nas, sizeof(nas), &s));

    uint8_t tmp[sizeof(uim)];
    const unsigned bad_offsets[] = { 0, 5, 8, 10, 14, 15, 25, 26, 31, 38, 53 };
    for (unsigned i = 0; i < sizeof(bad_offsets)/sizeof(*bad_offsets); ++i) {
        memcpy(tmp, uim, sizeof(uim));
        tmp[bad_offsets[i]] = 0xff;
        assert(!decode_status(UIM, 1, tmp, sizeof(uim), &s));
        assert(s.slots == 2 && s.card[0] == 1 && s.card[1] == 0);
    }
    memcpy(tmp, nas, sizeof(nas));
    tmp[21] = 3;
    assert(!decode_status(NAS, 1, tmp, sizeof(nas), &s));
    tmp[21] = 2;
    tmp[17] = 0;
    tmp[19] = 2;
    tmp[23] = 4;
    assert(decode_status(NAS, 1, tmp, sizeof(nas), &s));
    assert(!s.lte && !s.registration && s.packet_attach == 2);
    memcpy(tmp, wds, sizeof(wds));
    tmp[17] = 1;
    assert(decode_status(WDS, 1, tmp, sizeof(wds), &s) && s.connection == 1);
    puts("PASS QMI status parsing and invalid responses");
    return 0;
}
#else
#include <endian.h>
#include <linux/qrtr.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

static const struct {
    enum service svc;
    const uint8_t *response;
    size_t len;
} replies[] = {
    { UIM, uim, sizeof(uim) }, { NAS, nas, sizeof(nas) }, { WDS, wds, sizeof(wds) }
};

/* This program is built only into the temporary QEMU test filesystem. */
void test_radio(void)
{
    struct sockaddr_qrtr ns;
    socklen_t size = sizeof(ns);
    int server[3];
    for (unsigned i = 0; i < 3; i++) {
        server[i] = socket(AF_QIPCRTR, SOCK_DGRAM, 0);
        assert(server[i] >= 0);
        assert(getsockname(server[i], (struct sockaddr *)&ns, &size) == 0);
        ns.sq_port = QRTR_PORT_CTRL;
        struct qrtr_ctrl_pkt adv = {
            .cmd = htole32(QRTR_TYPE_NEW_SERVER),
            .server.service = htole32(replies[i].svc),
            .server.instance = htole32(1)
        };
        assert(sendto(server[i], &adv, sizeof(adv), 0,
                      (struct sockaddr *)&ns, size) == sizeof(adv));
    }
    pid_t child = fork();
    assert(child >= 0);
    if (!child) {
        alarm(10);
        for (unsigned i = 0; i < 3; i++) {
            uint8_t req[32];
            struct sockaddr_qrtr from;
            ssize_t n;
            do {
                n = recvfrom(server[i], req, sizeof(req), 0, (struct sockaddr *)&from, &size);
                assert(n >= 0);
            } while (from.sq_port == QRTR_PORT_CTRL);
            assert(from.sq_node == ns.sq_node && n == 7 && req[0] == 0);
            assert(!memcmp(req + 1, replies[i].response + 1, 4) && !req[5] && !req[6]);
            assert(sendto(server[i], replies[i].response, replies[i].len, 0,
                          (struct sockaddr *)&from, size) == (ssize_t)replies[i].len);
        }
        _exit(0);
    }
    struct radio_state s = {0};
    assert(!radio_status(ns.sq_node, &s));
    int status;
    assert(waitpid(child, &status, 0) == child && WIFEXITED(status) && !WEXITSTATUS(status));
    for (unsigned i = 0; i < 3; ++i)
        close(server[i]);
    assert(s.slots == 2 && s.card[0] == 1 && s.card[1] == 0);
    puts("PASS QRTR simulated UIM SIM1 present SIM2 absent");
    assert(s.registration == 1 && s.lte && s.packet_attach == 1 && s.connection == 2);
    puts("PASS QRTR simulated NAS LTE and WDS connected");
}
#endif
