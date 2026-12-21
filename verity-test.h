// SPDX-License-Identifier: GPL-2.0-only
// Single-use QEMU guest. devtmpfs is mounted and no other DM devices exist.
#include <linux/dm-ioctl.h>
#include "verity-fixture.h"

#define DM_HEADER(label) { .version = { DM_VERSION_MAJOR, 0, 0 }, \
                           .data_size = sizeof(struct dm_ioctl), .name = label }

// Each ioctl overwrites its request. Keep the table and commands separate.
struct dm_entry {
    struct dm_target_spec spec;
    char args[192];
};

struct dm_mapping {
    struct dm_ioctl create, resume, remove;
    struct {
        struct dm_ioctl header;
        struct dm_entry entries[2];
    } table;
};

#define DM_REQUESTS(label) .create = DM_HEADER(label), .resume = DM_HEADER(label), \
                           .remove = DM_HEADER(label), .table.header = DM_HEADER(label)

static int activate_readonly(long ctl, struct dm_mapping *map, unsigned count)
{
    struct dm_ioctl *header = &map->table.header;

    header->data_start = sizeof(*header);
    header->data_size = sizeof(*header) + count * sizeof(struct dm_entry);
    header->target_count = count;
    header->flags = DM_READONLY_FLAG;
    for (unsigned i = 0; i < count; ++i)
        map->table.entries[i].spec.next = sizeof(struct dm_entry);

    CHECK(IOCTL(ctl, DM_DEV_CREATE, &map->create) == 0, "create DM device");
    CHECK(IOCTL(ctl, DM_TABLE_LOAD, header) == 0, "load DM table");
    CHECK(IOCTL(ctl, DM_DEV_SUSPEND, &map->resume) == 0, "activate DM table");
    CHECK((map->resume.flags & DM_READONLY_FLAG) && map->resume.target_count == count,
          "read-only DM targets");
    return 1;
stop:
    return 0;
}

static int verity_test(unsigned index)
{
    static const char params[][2][32] = {
        { "/dev/vda " FIRST_START, "/dev/vda " SECOND_START },
        { "/dev/vdb " FIRST_START, "/dev/vdb " SECOND_START }
    };
    static struct dm_mapping linear = {
        DM_REQUESTS("spes-system"),
        .table.entries = {
            { .spec = { .length = FIRST_LENGTH, .target_type = "linear" } },
            { .spec = { .sector_start = FIRST_LENGTH, .length = SECOND_LENGTH,
                        .target_type = "linear" } }
        }
    };
    static struct dm_mapping verified = {
        DM_REQUESTS("spes-verified"),
        .table.entries = {
            { .spec = { .length = VERITY_SECTORS, .target_type = "verity" },
              .args = "1 /dev/dm-0 /dev/dm-0" VERITY_ARGS }
        }
    };
    static unsigned char buf[8192];
    long ctl = OPEN("/dev/mapper/control", O_RDWR);
    long fd;

    CHECK(ctl >= 0, "open device mapper");
    for (unsigned i = 0; i < 2; ++i)
        for (unsigned j = 0; j < sizeof(params[0][0]); ++j)
            linear.table.entries[i].args[j] = params[index][i][j];
    CHECK(activate_readonly(ctl, &linear, 2), "map logical system");
    // Ensure the intentionally altered block is readable below verity.
    fd = OPEN("/dev/dm-0", O_RDONLY);
    CHECK(fd >= 0, "open logical disk");
    CHECK(call(__NR_pread64, fd, (long)buf, 4096, BAD_OFFSET, 0) == 4096 &&
          buf[0] == 'X', "read altered block through dm-linear");
    CLOSE(fd);

    CHECK(activate_readonly(ctl, &verified, 1), "map verified system");
    CHECK(call(__NR_mount, (long)"/dev/dm-1", (long)"/system", (long)"ext4", 1, 0) == 0,
          "mount verified ext4");
    CHECK(check_file("/system/proof", "spes-ext4", 9), "verified ext4 read");
    CHECK(UNMOUNT("/system") == 0, "unmount ext4");
    SAY("PASS ext4 read-only fixture through dm-verity\n");

    fd = OPEN("/dev/dm-1", O_RDONLY);
    CHECK(fd >= 0, "open verified disk");
    CHECK(call(__NR_pread64, fd, (long)buf, sizeof(buf), SPLIT_OFFSET - 4096, 0)
          == sizeof(buf), "verify both sides of the extent boundary");
    SAY("PASS dm-linear verified read across two system extents\n");
    CHECK(call(__NR_pread64, fd, (long)buf, 4096, BAD_OFFSET, 0) == -EIO,
          "dm-verity must reject altered block");
    CLOSE(fd);
    CHECK(IOCTL(ctl, DM_DEV_REMOVE, &verified.remove) == 0, "remove verity mapping");
    CHECK(IOCTL(ctl, DM_DEV_REMOVE, &linear.remove) == 0, "remove linear mapping");
    CLOSE(ctl);
    SAY("PASS dm-verity rejected modified block with EIO\n");
    return 1;
stop:
    return 0;
}
