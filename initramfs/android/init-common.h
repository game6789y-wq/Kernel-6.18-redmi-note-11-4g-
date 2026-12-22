// SPDX-License-Identifier: GPL-2.0-only
// Shared by both freestanding arm64 test programs. No libc in the guest.
#include <linux/errno.h>
#include <linux/ioctl.h>
#include <asm/unistd.h>
#include <asm/fcntl.h>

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

#define IOCTL(fd, op, ptr) call(__NR_ioctl, fd, op, (long)(ptr), 0, 0)
#define CLOSE(fd) call(__NR_close, fd, 0, 0, 0, 0)
#define UNMOUNT(path) call(__NR_umount2, (long)(path), 0, 0, 0, 0)
#define BLK_SIZE64 _IOR(0x12, 114, unsigned long)

static int check_file(const char *path, const char *expect, unsigned len)
{
    char buf[128];
    long fd = OPEN(path, O_RDONLY);
    if (fd < 0 || len > sizeof(buf))
        return 0;
    long n = call(__NR_read, fd, (long)buf, sizeof(buf), 0, 0);
    CLOSE(fd);
    if (n != len)
        return 0;
    for (unsigned i = 0; i < len; ++i)
        if (buf[i] != expect[i])
            return 0;
    return 1;
}

static __attribute__((noreturn)) void restart(void)
{
    call(142, 0xfee1dead, 0x28121969, 0x01234567, 0, 0);
    for (;;) asm volatile("wfe");
}
