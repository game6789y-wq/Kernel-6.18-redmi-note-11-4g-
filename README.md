# Linux 6.18 for Redmi Note 11 4G

**English** · [ภาษาไทย](docs/README.th.md) · [Build guide](docs/building.md) · [Hardware and test details](docs/testing.md)

[![Build and test on main](https://github.com/game6789y-wq/Kernel-6.18-redmi-note-11-4g-/actions/workflows/spes.yml/badge.svg?branch=main)](https://github.com/game6789y-wq/Kernel-6.18-redmi-note-11-4g-/actions/workflows/spes.yml)

This project is porting Linux 6.18 to the Xiaomi Redmi Note 11 4G **`spes`** (Qualcomm SM6225, SM5602 device tree). You can build the kernel, boot it in QEMU and inspect the results without connecting a phone.

> [!CAUTION]
> **Do not flash the diagnostic images.** The diagnostic kernel runs a small test in memory and requests a restart after 30 seconds. Installing it over Android or recovery can cause a boot loop and leave recovery inaccessible.

## OrangeFox testing

The [OrangeFox guide](docs/OrangeFox.md) covers the SM5602 preflight, inactive boot installation and rollback ZIPs. Start with Check. It makes no partition changes. The installer keeps the running slot selected and requires closely matched v3 images. Android boot on a phone is unverified.

## Developer kernel

Run `PROFILE=kernel bash build.sh` in a fresh checkout to produce the arm64 [kernel and source package](docs/kernel.md). It supports external boot arguments, SCSI disk access and GPT partitions. The kernel download omits the diagnostic ramdisk. **Do not flash these files.**

## Can I use it on my phone?

There is no daily-use Android build yet. QEMU boots a virtual ARM64 machine with its own device tree. A passing run confirms the checks below. Booting on the phone, the display, touch input, storage, camera, audio and cellular service still need hardware testing. Support for other device variants is unconfirmed.

## See the results without building

1. Open [GitHub Actions](https://github.com/game6789y-wq/Kernel-6.18-redmi-note-11-4g-/actions/workflows/spes.yml) and select a successful run for the branch or commit you want.
2. Open a job and expand **Build and verify**. To read the log offline, download the matching ZIP under **Artifacts** on the run summary. Extract it and open `qemu.log`.
3. For a basic boot, look for `SPES PROBE | Linux 6.18 | initramfs reached`. For Android kernel tests, look for the `PASS` lines described in the [test guide](docs/testing.md).

| Profile | What the job checks | Artifact contents |
| --- | --- | --- |
| `kernel` | Checks the SM5602 DTB, then boots the built kernel with a read-only virtual SCSI disk in QEMU | Kernel, DTB, config, patched sources and checksums under `release/` |
| `diagnostic-only` | Boots a small RAM-based test and checks v2 and v3 image contents | [Diagnostic images and checksums](docs/diagnostic.md), logs and config |
| `io-check` | Checks UFS and USB driver symbols and device-tree links, then boots without a disk | Logs and config |
| `graphics-check` | Checks the Adreno 610, display controller and panel definitions, then boots in QEMU | Logs and config |
| `android-check` | Checks Binder, SELinux, storage, touch and virtual radios. Exercises V4L2, ALSA, simulated dual SIM and LTE status, and RMNET | Logs and config |

Artifact names start with `spes-6.18-` followed by the profile. For example, download `spes-6.18-android-check` to inspect the Android kernel tests.

See [camera, audio and cellular support](docs/phone.md) for the test signals, board assumptions and read-only modem status tool. The camera wiring is compiled separately and stays out of the boot images.

## Build locally

Follow the [Debian 13 setup](docs/building.md) and run the default profile from a fresh checkout.

```bash
bash build.sh
```

Results go to `linux-6.18/probe/`. Use a fresh checkout for each profile. The [build guide](docs/building.md) also covers running the touchscreen tests without building Linux.

## Find your way around

| Directory | What you’ll find |
| --- | --- |
| [`board/`](board/) | Pinned sources, SM6225 patches, camera support and the experimental FT3418 driver |
| [`scripts/`](scripts/) | Board preparation, kernel configuration and boot image packaging |
| [`initramfs/`](initramfs/) | The minimal boot program and the Android test program that run inside QEMU |
| [`tests/`](tests/) | Profile checks, device-tree checks, a test disk generator and touchscreen tests |
| [`tools/`](tools/) | Read-only QMI status queries over QRTR |
| [`docs/`](docs/) | Build instructions, hardware limitations and help reading the logs |

Found a build problem? [Open an issue](https://github.com/game6789y-wq/Kernel-6.18-redmi-note-11-4g-/issues/new) with the commit, profile, first error and a link to the run. Remove personal identifiers from any device logs.
