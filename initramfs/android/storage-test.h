// SPDX-License-Identifier: GPL-2.0-only
// QEMU only. /dev/dm-0 and dm-1 still back the running executable.
#include <linux/fscrypt.h>
#include "dm-test.h"
#include "crypt-fixture.h"

#define DATA_MOUNT() call(__NR_mount, (long)"/dev/dm-2", (long)"/data", (long)"f2fs", 6, (long)"inlinecrypt")
#define FILE_PATH "/data/private/spes-test"
#define BLOCK_FILE "/data/block-proof"
#ifdef TEST_DEFAULT_KEY
#define TARGET "default-key"
#define CRYPT_PARAMS "aes-xts-plain64 " FIXTURE_KEY " 0 /dev/spes-data 0 2 sector_size:4096 iv_large_sectors"
#else
#define TARGET "crypt"
#define CRYPT_PARAMS "aes-xts-plain64 " FIXTURE_KEY " 0 /dev/spes-data 0"
#endif

_Static_assert(sizeof(CRYPT_PARAMS) <= sizeof(((struct dm_entry *)0)->args), "DM arguments too long");

static int write_proof(const char *path, const char *marker, unsigned len)
{
    long fd = call(__NR_openat, -100, (long)path, O_CREAT|O_EXCL|O_WRONLY, 0600, 0);
    if (fd < 0)
        return 0;
    int ok = call(__NR_write, fd, (long)marker, len, 0, 0) == len &&
             call(__NR_fsync, fd, 0, 0, 0, 0) == 0;
    return CLOSE(fd) == 0 && ok;
}

static int storage_test(void)
{
    static struct dm_mapping crypt = {
        DM_REQUESTS("spes-data"),
        .table.entries = {
            { .spec = { .length = (256UL << 20) / 512, .target_type = TARGET },
              .args = CRYPT_PARAMS }
        }
    };
    static const char block_marker[] = "SPES-DM-CRYPT-6.18-ROUNDTRIP";
    static const char marker[] = "SPES-FSCRYPT-V2-ROUNDTRIP-6.18";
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
    long fd, ctl = OPEN("/dev/mapper/control", O_RDWR);
    CHECK(ctl >= 0, "open DM for userdata");
    CHECK(activate_dm(ctl, &crypt, 1, DM_SECURE_DATA_FLAG), "map encrypted userdata");
    CHECK(DATA_MOUNT() == 0, "mount F2FS over dm-" TARGET);
    // A control file outside the fscrypt directory isolates the two layers.
    CHECK(write_proof(BLOCK_FILE, block_marker, sizeof(block_marker)-1), "block proof write");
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
    CHECK(write_proof(FILE_PATH, marker, sizeof(marker)-1), "encrypted file write");
    CHECK(UNMOUNT("/data") == 0, "unmount F2FS");
    CHECK(DATA_MOUNT() == 0, "remount F2FS");
    CHECK(check_file(BLOCK_FILE, block_marker, sizeof(block_marker)-1), "block proof read");
    SAY("PASS dm-" TARGET " AES-256-XTS F2FS remount and readback\n");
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
    CHECK(IOCTL(ctl, DM_DEV_REMOVE, &crypt.remove) == 0, "remove crypt mapping");
    CLOSE(ctl);
    SAY("PASS F2FS fscrypt v2 AES-256-XTS/CTS remount and readback\n");
    return 1;
stop:
    return 0;
}
