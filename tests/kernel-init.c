// SPDX-License-Identifier: GPL-2.0-only
// Volatile QEMU fixture only. Never installed in the published kernel.
#include "../initramfs/android/init-common.h"

void _start(void)
{
    static const long delay[] = {0, 50000000};
    static const char marker[] = "spes-scsi-gpt";
    long fd = -1;
    CHECK(MOUNT("/dev", "devtmpfs") == 0, "devtmpfs");
    for (int i = 0; i < 200; i++) {
        fd = OPEN("/dev/sda1", O_RDONLY);
        if (fd >= 0)
            break;
        call(__NR_nanosleep, (long)delay, 0, 0, 0, 0);
    }
    CHECK(fd >= 0, "GPT partition on SCSI disk");
    CLOSE(fd);
    CHECK(call(__NR_mount, (long)"/dev/sda1", (long)"/mnt", (long)"ext4",
               1 /* MS_RDONLY */, 0) == 0, "read-only ext4");
    CHECK(check_file("/mnt/marker", marker, sizeof(marker) - 1), "disk marker");
    CHECK(UNMOUNT("/mnt") == 0, "unmount ext4");
    SAY("PASS read-only ext4 on GPT /dev/sda1 via virtio-scsi\n");
stop:
    restart();
}
