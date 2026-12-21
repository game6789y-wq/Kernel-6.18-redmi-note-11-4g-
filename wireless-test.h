// SPDX-License-Identifier: GPL-2.0-only
// QEMU-only checks. No scan, pairing, or connection to a radio.
static int wireless_test(void)
{
    // Linux arm64 AF_QIPCRTR/SOCK_DGRAM and AF_BLUETOOTH/SOCK_RAW/BTPROTO_HCI
    static const unsigned char create[] = { 0xff, 0x80 };
    unsigned char reply[4];
    struct {
        unsigned short count, pad;
        struct { unsigned short id, reserved; unsigned flags; } dev[1];
    } list = { .count = 1 };
    long fd, vhci, n;
    CHECK(MOUNT("/sys", "sysfs") == 0, "sysfs mount");
    fd = OPEN("/sys/class/net/wlan0/phy80211", O_RDONLY | O_DIRECTORY);
    CHECK(fd >= 0, "first virtual Wi-Fi phy");
    CLOSE(fd);
    fd = OPEN("/sys/class/net/wlan1/phy80211", O_RDONLY | O_DIRECTORY);
    CHECK(fd >= 0, "second virtual Wi-Fi phy");
    CLOSE(fd);
    SAY("PASS mac80211_hwsim wlan0 and wlan1\n");

    fd = call(__NR_socket, 42, 2, 0, 0, 0);
    CHECK(fd >= 0, "QRTR socket");
    CLOSE(fd);
    SAY("PASS Qualcomm IPC Router socket\n");

    fd = call(__NR_socket, 31, 3, 1, 0, 0);
    CHECK(fd >= 0, "HCI socket");
    CHECK(IOCTL(fd, _IOR('H', 210, int), &list) == 0 && list.count == 0,
          "empty initial HCI list");
    SAY("HCI list empty, creating VHCI controller\n");
    vhci = OPEN("/dev/vhci", O_RDWR | O_NONBLOCK);
    CHECK(vhci >= 0, "open virtual Bluetooth controller");
    CHECK(call(__NR_write, vhci, (long)create, sizeof(create), 0, 0) == 2,
          "create VHCI controller");
    // The raw controller can flush its read queue during setup. Never
    // wait for a packet that may already have been discarded.
    n = call(__NR_read, vhci, (long)reply, sizeof(reply), 0, 0);
    CHECK(n == -EAGAIN || (n == 4 && reply[0] == create[0] &&
          reply[1] == create[1]), "VHCI response");
    if (n == -EAGAIN)
        SAY("VHCI reply unavailable, checking HCI list and sysfs\n");
    // This isolated guest creates exactly one controller, starting at hci0.
    list.count = 1;
    CHECK(IOCTL(fd, _IOR('H', 210, int), &list) == 0 && list.count == 1 &&
          list.dev[0].id == 0, "new HCI device");
    CHECK(n == -EAGAIN || list.dev[0].id == (reply[2] | (reply[3] << 8)),
          "HCI device ID");
    CLOSE(fd);
    fd = OPEN("/sys/class/bluetooth/hci0", O_RDONLY | O_DIRECTORY);
    CHECK(fd >= 0, "VHCI sysfs registration");
    CLOSE(fd);
    CLOSE(vhci);
    SAY("PASS Bluetooth VHCI device enumeration\n");
    return 1;
stop:
    return 0;
}
