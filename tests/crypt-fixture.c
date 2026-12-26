// SPDX-License-Identifier: GPL-2.0-only
// Host-side interoperability check for the disposable 256 MiB QEMU image.
// No loop devices or privileged host mappings are needed.
#include <endian.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <openssl/evp.h>
#include "crypt-fixture.h"

#ifndef FIXTURE_SECTOR
#define FIXTURE_SECTOR 512
#endif
enum { SECTOR = FIXTURE_SECTOR, SECTORS = (256 << 20) / SECTOR };

static int transform(EVP_CIPHER_CTX *ctx, const unsigned char *key, int encrypt)
{
    unsigned char in[SECTOR], out[SECTOR + EVP_MAX_BLOCK_LENGTH];

    if (!EVP_CipherInit_ex(ctx, EVP_aes_256_xts(), NULL, key, NULL, encrypt))
        return 0;
    for (uint64_t sector = 0; sector < SECTORS; ++sector) {
        // Each synthetic mapping numbers its data units from zero.
        uint64_t iv[2] = { htole64(sector), 0 };
        int n, tail;
        if (fread(in, 1, SECTOR, stdin) != SECTOR ||
            !EVP_CipherInit_ex(ctx, NULL, NULL, NULL, (unsigned char *)iv, -1) ||
            !EVP_CipherUpdate(ctx, out, &n, in, SECTOR) ||
            !EVP_CipherFinal_ex(ctx, out + n, &tail) || n + tail != SECTOR ||
            fwrite(out, 1, SECTOR, stdout) != SECTOR)
            return 0;
    }
    return getchar() == EOF && !ferror(stdin) && fflush(stdout) == 0;
}

int main(int argc, char **argv)
{
    if (argc != 2 || (strcmp(argv[1], "encrypt") && strcmp(argv[1], "decrypt")))
        return 2;
    long len = 0;
    unsigned char *key = OPENSSL_hexstr2buf(FIXTURE_KEY, &len);
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    int ok = ctx && key && len == 64 && transform(ctx, key, !strcmp(argv[1], "encrypt"));
    EVP_CIPHER_CTX_free(ctx);
    OPENSSL_free(key);
    if (!ok)
        fputs("Failed to process the 256 MiB userdata fixture\n", stderr);
    return !ok;
}
