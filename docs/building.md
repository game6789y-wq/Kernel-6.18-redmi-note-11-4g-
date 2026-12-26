# Build and test Linux 6.18

[Project overview](../README.md) · [ภาษาไทย](README.th.md) · [What the checks cover](testing.md)

Use an x86-64 Debian 13 environment with Bash, an internet connection and a **fresh checkout per profile**. The [CI workflow](../.github/workflows/spes.yml) uses a Debian `trixie` container. All tests run on the build host or in QEMU. Leave your phone disconnected.

## Install the tools

Run these package commands as root on the build host or inside a disposable container. The package list covers all five profiles.

```bash
apt-get update
apt-get install -y --no-install-recommends \
  build-essential patch gcc-aarch64-linux-gnu flex bison bc libelf-dev \
  libssl-dev device-tree-compiler mkbootimg cpio python3 curl ca-certificates \
  xz-utils qemu-system-arm git libc6-dev-arm64-cross e2fsprogs f2fs-tools fdisk
```

Both `android-check` and `kernel` use `libc6-dev-arm64-cross` and `e2fsprogs`. The former also needs `f2fs-tools`, the latter `fdisk` for `sfdisk`. The cross libc package supplies static linking support and pulls in the arm64 Linux headers for the guest tests. Make sure `/usr/sbin` is on your `PATH` so the filesystem tools can be found.

## Get the source

From the [repository](https://github.com/game6789y-wq/Kernel-6.18-redmi-note-11-4g-), choose **Code → Download ZIP**, extract the archive and open a shell in the directory that contains `build.sh`.

To use Git instead, the commands below fetch a shallow checkout of `main` using the repository’s SHA-256 object format. Choose a new directory name if `spes-6.18` already exists.

```bash
git init --object-format=sha256 spes-6.18
cd spes-6.18
git remote add origin https://github.com/game6789y-wq/Kernel-6.18-redmi-note-11-4g-.git
git fetch --depth=1 origin main
git checkout --detach FETCH_HEAD
```

## Choose one profile

Run **one** command from the project root as a regular user. Each build downloads the Linux 6.18 archive, verifies the sources, applies the selected patches and runs the checks.

| Goal | Command |
| --- | --- |
| Build and inspect the diagnostic images | `bash build.sh` |
| Check UFS and USB definitions | `PROFILE=io-check bash build.sh` |
| Check graphics and display definitions | `PROFILE=graphics-check bash build.sh` |
| Build the [arm64 developer kernel](kernel.md) and check a GPT disk | `PROFILE=kernel bash build.sh` |
| Run the combined Android kernel tests | `PROFILE=android-check bash build.sh` |

Builds share the paths `linux.tar.xz` and `linux-6.18/`. For another run, use a new checkout so that patches, configuration and results stay separate. Both generated paths are ignored by Git.

## Check the result

After a successful build, open `linux-6.18/probe/qemu.log` and `linux-6.18/probe/kernel.config`. For a quick summary, run the following from the project root.

```bash
grep -E 'SPES PROBE|PASS |FAIL ' linux-6.18/probe/qemu.log
```

The `kernel` profile places its compressed Image, all three DTBs, config, complete patched source, build details and SHA-256 checksums in `linux-6.18/probe/release/`. It has no bundled ramdisk. Only `diagnostic-only` exports boot images. The `android-check` job tests a temporary v3 pair and keeps its layout report. Follow the [diagnostic archive guide](diagnostic.md) to check their hashes. The other profiles export logs and configuration. [Read the test guide](testing.md) for expected messages and remaining hardware work.

## Test the touchscreen decoder only

This short test uses the host GCC and synthetic FT3418 reports. You can run it before downloading any kernel sources.

```bash
gcc -Wall -Werror -Iboard/touchscreen tests/test-fts.c -o test-fts
./test-fts
```

Both `PASS FT3418 frame decoder` and `PASS FT3418 sample recovery` should appear.

## Troubleshooting

| Symptom | What to check |
| --- | --- |
| Git rejects the object format | Use the source ZIP or the Git version in Debian 13. |
| A checksum fails | Stop and check the download and [source manifests](../board/). Keep checksum verification enabled. |
| Existing output or an already applied patch | Save any logs you want to keep and start in a new checkout. |
| A profile fails after compilation | Find the first failing command in **Build and verify**. If QEMU ran, inspect `linux-6.18/probe/qemu.log` locally. |
| The kernel reports corruption on block 16384 in `android-check` | The test changes that block on purpose. Confirm that the log also reports `PASS dm-verity rejected modified block with EIO`. |

## Package and test the OrangeFox ZIPs

In the Debian 13 build environment, enable arm64 packages with `dpkg --add-architecture arm64`, run `apt-get update` and add `libssl-dev:arm64` alongside the native `libssl-dev`. Build the kernel first. From the same checkout, run the following command with a new output directory.

```bash
bash recovery/build.sh linux-6.18/probe/release orangefox-output
```

The script uses the exact kernel, all three board files, libfdt and source archive from that build. It runs host tests on file-backed A/B fixtures and boots the same kernel in QEMU. Host tests cover both slots on each of the three board layouts. A minimal recovery test program supplies all three synthetic firmware trees and property replies. It executes all three packaged arm64 binaries with real block-device calls on a disposable GPT disk. No phone is required. See the [OrangeFox guide](OrangeFox.md) for the release limits.
