// SPDX-License-Identifier: GPL-2.0-only
// Single-use QEMU guest. devtmpfs is mounted and no other DM devices exist.
#include <linux/dm-ioctl.h>
#include "verity-fixture.h"

#define DM_HEADER { .version = { DM_VERSION_MAJOR, 0, 0 }, \
                    .data_size = sizeof(struct dm_ioctl), .name = "spes-system" }

static int verity_test(unsigned index)
{
    static struct dm_ioctl create = DM_HEADER, resume = DM_HEADER, remove = DM_HEADER;
    static struct {
        struct dm_ioctl header;
        struct dm_target_spec target;
        char args[192];
    } table = {
        .header = DM_HEADER,
        .target = { .length = VERITY_SECTORS, .target_type = "verity" }
    };
    static const char *const params[] = {
        "1 /dev/vda /dev/vda" VERITY_ARGS,
        "1 /dev/vdb /dev/vdb" VERITY_ARGS
    };
    static unsigned char buf[4096];
    const char *args = params[index];
    long ctl = OPEN("/dev/mapper/control", O_RDWR);
    long fd;

    CHECK(ctl >= 0, "open device mapper");
    CHECK(IOCTL(ctl, DM_DEV_CREATE, &create) == 0, "create dm-0");
    for (unsigned i = 0; args[i]; ++i)
        table.args[i] = args[i];
    table.header.data_size = sizeof(table);
    table.header.data_start = sizeof(table.header);
    table.header.target_count = 1;
    table.header.flags = DM_READONLY_FLAG;
    table.target.next = sizeof(table) - sizeof(table.header);
    CHECK(IOCTL(ctl, DM_TABLE_LOAD, &table) == 0, "load verity table");
    CHECK(IOCTL(ctl, DM_DEV_SUSPEND, &resume) == 0, "activate verity");
    CHECK(call(__NR_mount, (long)"/dev/dm-0", (long)"/system", (long)"ext4", 1, 0) == 0,
          "mount verified ext4");
    CHECK(check_file("/system/proof", "spes-ext4", 9), "verified ext4 read");
    CHECK(UNMOUNT("/system") == 0, "unmount ext4");
    SAY("PASS ext4 read-only fixture through dm-verity\n");

    fd = OPEN("/dev/dm-0", O_RDONLY);
    CHECK(fd >= 0, "open verified disk");
    CHECK(call(__NR_pread64, fd, (long)buf, sizeof(buf), BAD_OFFSET, 0) == -EIO,
          "dm-verity must reject altered block");
    CLOSE(fd);
    CHECK(IOCTL(ctl, DM_DEV_REMOVE, &remove) == 0, "remove verity mapping");
    CLOSE(ctl);
    SAY("PASS dm-verity rejected modified block with EIO\n");
    return 1;
stop:
    return 0;
}
