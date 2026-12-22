// SPDX-License-Identifier: GPL-2.0-only
// QEMU second stage, executed from verified ext4 by the initial PID 1.
#include "init-common.h"
#include "storage-test.h"
#include "wireless-test.h"

void _start(void)
{
    static const char *const nodes[] = {
        "/binderfs/binder", "/binderfs/hwbinder", "/binderfs/vndbinder"
    };
    char enforce = 0;
    CHECK(call(__NR_getpid, 0, 0, 0, 0, 0) == 1, "second stage PID");
    CHECK(check_file("/system/proof", "spes-ext4", 9), "second stage system mount");
    SAY("PASS verified /system/bin/init running as PID 1\n");
    CHECK(MOUNT("/selinux", "selinuxfs") == 0, "mount selinuxfs");
    long fd = OPEN("/selinux/enforce", 0);
    CHECK(fd >= 0, "open enforce");
    CHECK(call(63, fd, (long)&enforce, 1, 0, 0) == 1 && enforce == '1',
          "enforcing flag");
    call(57, fd, 0, 0, 0, 0);
    SAY("PASS selinuxfs enforce=1 (no Android policy loaded)\n");
    CHECK(MOUNT("/binderfs", "binder") == 0, "mount binderfs");
    for (unsigned i = 0; i < sizeof(nodes)/sizeof(nodes[0]); i++) {
        int version = 0;
        fd = OPEN(nodes[i], 2);
        CHECK(fd >= 0, "open binder device");
        // arm64 BINDER_VERSION = _IOWR('b', 9, struct binder_version)
        CHECK(call(29, fd, 0xc0046209, (long)&version, 0, 0) == 0 &&
              version == 8, "binder protocol");
        call(57, fd, 0, 0, 0, 0);
    }
    SAY("PASS binder hwbinder vndbinder protocol=8\n");
    CHECK(storage_test(), "storage test");
    CHECK(wireless_test(), "wireless test");
stop:
    restart();
}
