// SPDX-License-Identifier: GPL-2.0-only
// Freestanding arm64 PID 1 for QEMU only. Only generated VirtIO fixtures are attached.
static long call(long nr, long a, long b, long c, long d, long e)
{
    register long x8 asm("x8") = nr;
    register long x0 asm("x0") = a;
    register long x1 asm("x1") = b;
    register long x2 asm("x2") = c;
    register long x3 asm("x3") = d;
    register long x4 asm("x4") = e;
    asm volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2),
                 "r"(x3), "r"(x4) : "memory", "cc");
    return x0;
}

#define SAY(s) call(64, 1, (long)(s), sizeof(s)-1, 0, 0)
#define CHECK(test, label) do { if (!(test)) { SAY("FAIL " label "\n"); goto stop; } } while (0)
#define MOUNT(dir, fs) call(40, (long)"none", (long)(dir), (long)(fs), 0, 0)
#define OPEN(path, flags) call(56, -100, (long)(path), flags, 0, 0)

#include "storage-test.h"
#include "wireless-test.h"

void _start(void)
{
    static const char *const nodes[] = {
        "/binderfs/binder", "/binderfs/hwbinder", "/binderfs/vndbinder"
    };
    char enforce = 0;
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
    call(142, 0xfee1dead, 0x28121969, 0x01234567, 0, 0);
    for (;;) asm volatile("wfe");
}
