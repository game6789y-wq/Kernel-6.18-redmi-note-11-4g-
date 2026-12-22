// SPDX-License-Identifier: GPL-2.0-only
// Keep both read-only mappings active for the life of /system.
#include "dm-test.h"
#include "verity-fixture.h"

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
    CHECK(activate_dm(ctl, &linear, 2, DM_READONLY_FLAG), "map logical system");
    // Ensure the intentionally altered block is readable below verity.
    fd = OPEN("/dev/dm-0", O_RDONLY);
    CHECK(fd >= 0, "open logical disk");
    CHECK(call(__NR_pread64, fd, (long)buf, 4096, BAD_OFFSET, 0) == 4096 &&
          buf[0] == 'X', "read altered block through dm-linear");
    CLOSE(fd);

    CHECK(activate_dm(ctl, &verified, 1, DM_READONLY_FLAG), "map verified system");
    CHECK(call(__NR_mount, (long)"/dev/dm-1", (long)"/system", (long)"ext4", 1, 0) == 0,
          "mount verified ext4");
    CHECK(check_file("/system/proof", "spes-ext4", 9), "verified ext4 read");
    SAY("PASS ext4 read-only fixture through dm-verity\n");

    fd = OPEN("/dev/dm-1", O_RDONLY);
    CHECK(fd >= 0, "open verified disk");
    CHECK(call(__NR_pread64, fd, (long)buf, sizeof(buf), SPLIT_OFFSET - 4096, 0)
          == sizeof(buf), "verify both sides of the extent boundary");
    SAY("PASS dm-linear verified read across two system extents\n");
    CHECK(call(__NR_pread64, fd, (long)buf, 4096, BAD_OFFSET, 0) == -EIO,
          "dm-verity must reject altered block");
    CLOSE(fd);
    CLOSE(ctl);
    SAY("PASS dm-verity rejected modified block with EIO\n");
    return 1;
stop:
    return 0;
}
