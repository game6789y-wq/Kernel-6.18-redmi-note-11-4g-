// SPDX-License-Identifier: GPL-2.0-only
// Exercise the kernel MAP transmit path over a dummy device in QEMU.
#include <arpa/inet.h>
#include <assert.h>
#include <errno.h>
#include <linux/rtnetlink.h>
#include <net/if.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

struct request {
    struct nlmsghdr hdr;
    struct ifinfomsg link;
    unsigned char attrs[128];
};

static struct rtattr *attr(struct request *r, int type, const void *value, size_t n)
{
    size_t pos = NLMSG_ALIGN(r->hdr.nlmsg_len);
    assert(pos + RTA_SPACE(n) <= sizeof(*r));
    struct rtattr *a = (struct rtattr *)((char *)r + pos);
    a->rta_type = type;
    a->rta_len = RTA_LENGTH(n);
    if (n)
        memcpy(RTA_DATA(a), value, n);
    r->hdr.nlmsg_len = pos + RTA_SPACE(n);
    return a;
}

static void make_link(unsigned parent)
{
    int fd = socket(AF_NETLINK, SOCK_RAW, NETLINK_ROUTE);
    assert(fd >= 0);
    struct request r = {
        .hdr = { .nlmsg_len = NLMSG_LENGTH(sizeof(r.link)), .nlmsg_seq = 1,
                 .nlmsg_type = RTM_NEWLINK,
                 .nlmsg_flags = NLM_F_REQUEST | NLM_F_ACK | NLM_F_CREATE | NLM_F_EXCL }
    };
    uint16_t mux = 7;
    attr(&r, IFLA_LINK, &parent, sizeof(parent));
    attr(&r, IFLA_IFNAME, "rmnet7", sizeof("rmnet7"));
    struct rtattr *info = attr(&r, IFLA_LINKINFO | NLA_F_NESTED, NULL, 0);
    attr(&r, IFLA_INFO_KIND, "rmnet", sizeof("rmnet"));
    struct rtattr *data = attr(&r, IFLA_INFO_DATA | NLA_F_NESTED, NULL, 0);
    attr(&r, IFLA_RMNET_MUX_ID, &mux, sizeof(mux));
    char *end = (char *)&r + r.hdr.nlmsg_len;
    data->rta_len = end - (char *)data;
    info->rta_len = end - (char *)info;
    struct sockaddr_nl kernel = { .nl_family = AF_NETLINK };
    assert(sendto(fd, &r, r.hdr.nlmsg_len, 0, (struct sockaddr *)&kernel,
                  sizeof(kernel)) == r.hdr.nlmsg_len);
    struct { struct nlmsghdr h; struct nlmsgerr ack; } response;
    assert(recv(fd, &response, sizeof(response), 0) == sizeof(response));
    assert(response.h.nlmsg_type == NLMSG_ERROR && response.h.nlmsg_seq == 1);
    if (response.ack.error)
        fprintf(stderr, "RMNET: %s\n", strerror(-response.ack.error));
    assert(!response.ack.error);
    close(fd);
}

static void up(int fd, const char *name)
{
    struct ifreq req = { .ifr_flags = IFF_UP };
    strcpy(req.ifr_name, name);
    assert(ioctl(fd, SIOCSIFFLAGS, &req) == 0);
}

static unsigned long long packets(const char *path)
{
    unsigned long long n;
    FILE *f = fopen(path, "r");
    assert(f && fscanf(f, "%llu", &n) == 1);
    fclose(f);
    return n;
}

void test_rmnet(void)
{
    const char *parent = "/sys/class/net/dummy0/statistics/tx_packets";
    const char *child = "/sys/class/net/rmnet7/statistics/tx_packets";
    unsigned dummy = if_nametoindex("dummy0");
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    assert(fd >= 0 && dummy);
    up(fd, "dummy0");
    make_link(dummy);
    assert(if_nametoindex("rmnet7"));
    struct ifreq req = { .ifr_name = "rmnet7" };
    struct sockaddr_in dst = { .sin_family = AF_INET };
    dst.sin_addr.s_addr = htonl(0xc0000201); /* TEST-NET-1 */
    memcpy(&req.ifr_addr, &dst, sizeof(dst));
    assert(ioctl(fd, SIOCSIFADDR, &req) == 0);
    dst.sin_addr.s_addr = htonl(0xffffff00);
    memcpy(&req.ifr_netmask, &dst, sizeof(dst));
    assert(ioctl(fd, SIOCSIFNETMASK, &req) == 0);
    up(fd, "rmnet7");
    assert(setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, "rmnet7", sizeof("rmnet7")) == 0);
    unsigned long long before = packets(parent), tx = packets(child);
    dst.sin_addr.s_addr = htonl(0xc0000202);
    dst.sin_port = htons(9999);
    assert(sendto(fd, "spes", 4, 0, (struct sockaddr *)&dst, sizeof(dst)) == 4);
    assert(packets(child) > tx && packets(parent) > before);
    close(fd);
    puts("PASS RMNET mux 7 UDP transmit to dummy0");
}
