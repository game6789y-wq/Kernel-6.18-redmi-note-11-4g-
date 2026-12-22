// SPDX-License-Identifier: GPL-2.0-only
// QEMU second stage, executed from verified ext4 by the initial PID 1.
#include "init-common.h"
#include "storage-test.h"
#include "wireless-test.h"

/* Run the libc-based media and radio checks as a child. Keep the verified
 * second stage as PID 1 so it can report an abnormal exit and restart. */
static int phone_test(void)
{
    static const char *const argv[] = { "/system/bin/phone-test", 0 };
    static const char *const env[] = { 0 };
    int status = -1;
    long pid = call(__NR_clone, 17 /* SIGCHLD */, 0, 0, 0, 0);
    if (!pid) {
        call(__NR_execve, (long)argv[0], (long)argv, (long)env, 0, 0);
        call(__NR_exit, 127, 0, 0, 0, 0);
    }
    return pid > 0 && call(__NR_wait4, pid, (long)&status, 0, 0, 0) == pid &&
           status == 0;
}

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
    CHECK(phone_test(), "media and cellular test process");
    SAY("PASS media and cellular test process\n");
stop:
    restart();
}
