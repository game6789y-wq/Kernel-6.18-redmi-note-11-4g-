// SPDX-License-Identifier: GPL-2.0-only
// Included only by the freestanding QEMU PID 1. All disks are disposable.
#include <linux/fscrypt.h>
#include <linux/errno.h>
#include <asm/unistd.h>
#include <asm/fcntl.h>

#define IOCTL(fd, op, ptr) call(__NR_ioctl, fd, op, (long)(ptr), 0, 0)
#define CLOSE(fd) call(__NR_close, fd, 0, 0, 0, 0)
#define UNMOUNT(path) call(__NR_umount2, (long)(path), 0, 0, 0, 0)
#define DATA_MOUNT() call(__NR_mount, (long)data, (long)"/data", (long)"f2fs", 6, (long)"inlinecrypt")
#define FILE_PATH "/data/private/spes-test"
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

static int storage_test(void)
{
    static const char *const disks[] = {"/dev/vda", "/dev/vdb"};
    static const char marker[] = "SPES-FSCRYPT-V2-ROUNDTRIP-6.18";
    static const char proof[] = "spes-ext4";
    static struct {
        struct fscrypt_add_key_arg arg;
        unsigned char key[64];
    } request;
    static struct fscrypt_policy_v2 policy = {
        .version = FSCRYPT_POLICY_V2,
        .contents_encryption_mode = FSCRYPT_MODE_AES_256_XTS,
        .filenames_encryption_mode = FSCRYPT_MODE_AES_256_CTS,
        .flags = FSCRYPT_POLICY_FLAG_IV_INO_LBLK_64 | FSCRYPT_POLICY_FLAGS_PAD_16
    };
    const char *system = 0, *data = 0;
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
        if (bytes == (64UL << 20))
            system = disks[i];
        if (bytes == (256UL << 20))
            data = disks[i];
    }
    CHECK(system && data, "fixture sizes");
    CHECK(call(__NR_mount, (long)system, (long)"/system", (long)"ext4", 1, 0) == 0,
          "mount ext4");
    CHECK(check_file("/system/proof", proof, sizeof(proof)-1), "ext4 read");
    CHECK(UNMOUNT("/system") == 0, "unmount ext4");
    SAY("PASS ext4 read-only fixture\n");

    CHECK(DATA_MOUNT() == 0, "mount F2FS");
    CHECK(call(__NR_mkdirat, -100, (long)"/data/private", 0700, 0, 0) == 0,
          "create encrypted directory");
    fd = OPEN("/data/private", O_RDONLY | O_DIRECTORY);
    CHECK(fd >= 0, "open directory");
    // This deterministic key is exclusively for synthetic test data.
    for (unsigned i = 0; i < sizeof(request.key); ++i)
        request.key[i] = i + 1;
    request.arg.raw_size = sizeof(request.key);
    request.arg.key_spec.type = FSCRYPT_KEY_SPEC_TYPE_IDENTIFIER;
    CHECK(IOCTL(fd, FS_IOC_ADD_ENCRYPTION_KEY, &request) == 0, "add key");
    for (unsigned i = 0; i < FSCRYPT_KEY_IDENTIFIER_SIZE; ++i)
        policy.master_key_identifier[i] = request.arg.key_spec.u.identifier[i];
    CHECK(IOCTL(fd, FS_IOC_SET_ENCRYPTION_POLICY, &policy) == 0, "set v2 policy");
    CLOSE(fd);
    fd = call(__NR_openat, -100, (long)FILE_PATH, O_CREAT|O_EXCL|O_WRONLY, 0600, 0);
    CHECK(fd >= 0, "create encrypted file");
    CHECK(call(__NR_write, fd, (long)marker, sizeof(marker)-1, 0, 0) == sizeof(marker)-1,
          "encrypted write");
    CHECK(call(__NR_fsync, fd, 0, 0, 0, 0) == 0, "fsync");
    CLOSE(fd);
    CHECK(UNMOUNT("/data") == 0, "unmount F2FS");
    CHECK(DATA_MOUNT() == 0, "remount F2FS");
    fd = OPEN(FILE_PATH, O_RDONLY);
    CHECK(fd == -ENOKEY || fd == -ENOENT, "plaintext lookup without key");
    SAY("PASS F2FS plaintext lookup blocked without key\n");
    fd = OPEN("/data", O_RDONLY | O_DIRECTORY);
    CHECK(fd >= 0, "open F2FS root");
    for (unsigned i = 0; i < FSCRYPT_KEY_IDENTIFIER_SIZE; ++i)
        request.arg.key_spec.u.identifier[i] = 0;
    CHECK(IOCTL(fd, FS_IOC_ADD_ENCRYPTION_KEY, &request) == 0, "restore key");
    CLOSE(fd);
    CHECK(check_file(FILE_PATH, marker, sizeof(marker)-1), "decrypt after remount");
    CHECK(UNMOUNT("/data") == 0, "final unmount");
    SAY("PASS F2FS fscrypt v2 AES-256-XTS/CTS remount and readback\n");
    return 1;
stop:
    return 0;
}
