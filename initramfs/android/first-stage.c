// SPDX-License-Identifier: GPL-2.0-only
// QEMU only. Discover the two generated disks before executing from /system.
#include "init-common.h"
#include "verity-test.h"

void _start(void)
{
    static const char *const argv[] = { "/system/bin/init", "second_stage", 0 };
    static const char *const env[] = { 0 };
    static const char *const disks[] = {"/dev/vda", "/dev/vdb"};
    const char *data = 0;
    int super_disk = -1;
    long fd;
    CHECK(MOUNT("/dev", "devtmpfs") == 0, "devtmpfs");
    for (unsigned i = 0; i < 2; ++i) {
        unsigned long bytes = 0;
        static const long delay[] = {0, 50000000};
        for (int retry = 0; retry < 100; ++retry) {
            fd = OPEN(disks[i], O_RDONLY);
            if (fd >= 0)
                break;
            call(__NR_nanosleep, (long)delay, 0, 0, 0, 0);
        }
        CHECK(fd >= 0 && IOCTL(fd, BLK_SIZE64, &bytes) == 0, "virtio disk");
        CLOSE(fd);
        if (bytes == SUPER_BYTES)
            super_disk = i;
        if (bytes == (256UL << 20))
            data = disks[i];
    }
    CHECK(super_disk >= 0 && data, "fixture sizes");
    CHECK(verity_test(super_disk), "verified system fixture");

    CHECK(call(__NR_symlinkat, (long)data, -100, (long)"/dev/spes-data", 0, 0) == 0,
          "link disposable userdata");
    SAY("PASS first stage mounted verified system\n");
    call(__NR_execve, (long)argv[0], (long)argv, (long)env, 0, 0);
    SAY("FAIL exec verified /system/bin/init\n");
stop:
    restart();
}
