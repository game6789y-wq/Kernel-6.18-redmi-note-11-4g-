// SPDX-License-Identifier: GPL-2.0-only
#include <linux/dm-ioctl.h>

#define DM_HEADER(label) { .version = { DM_VERSION_MAJOR, 0, 0 }, \
                           .data_size = sizeof(struct dm_ioctl), .name = label }

// Each ioctl overwrites its request. Keep the table and commands separate.
struct dm_entry {
    struct dm_target_spec spec;
    char args[320];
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

static int activate_dm(long ctl, struct dm_mapping *map, unsigned count, unsigned flags)
{
    struct dm_ioctl *header = &map->table.header;

    CHECK(count > 0 && count <= 2, "DM entry count");
    header->data_start = sizeof(*header);
    header->data_size = sizeof(*header) + count * sizeof(struct dm_entry);
    header->target_count = count;
    header->flags = flags;
    for (unsigned i = 0; i < count; ++i)
        map->table.entries[i].spec.next = sizeof(struct dm_entry);

    CHECK(IOCTL(ctl, DM_DEV_CREATE, &map->create) == 0, "create DM device");
    CHECK(IOCTL(ctl, DM_TABLE_LOAD, header) == 0, "load DM table");
    CHECK(IOCTL(ctl, DM_DEV_SUSPEND, &map->resume) == 0, "activate DM table");
    CHECK(((map->resume.flags ^ flags) & DM_READONLY_FLAG) == 0 &&
          map->resume.target_count == count, "DM access mode and target count");
    return 1;
stop:
    return 0;
}
