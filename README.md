# Linux 6.18 for Redmi Note 11 4G

**English** · [ภาษาไทย](docs/README.th.md) · [OrangeFox development guide](docs/OrangeFox.md) · [Build guide](docs/building.md) · [Test details](docs/testing.md)

[![Build and test on main](https://github.com/game6789y-wq/Kernel-6.18-redmi-note-11-4g-/actions/workflows/spes.yml/badge.svg?branch=main)](https://github.com/game6789y-wq/Kernel-6.18-redmi-note-11-4g-/actions/workflows/spes.yml)

An experimental ARM64 port of Linux 6.18 for the Xiaomi Redmi Note 11 4G (`spes`, Qualcomm SM6225).

## Development build · alpha.3

One kernel carries [three board trees](docs/kernel.md). The kernel and OrangeFox match the power chips and NFC wiring before selecting a tree. Ambiguous layouts are rejected.

| Board ID | Device | Hardware |
| --- | --- | --- |
| `0x20022` | spes | MAX77729 |
| `0x40022` | spes | SM5602 |
| `0x30022` | spesn | SM5602 and ST21NFC |

Read the [development guide](docs/OrangeFox.md#board-selection) for the checks and limits. Android boot, battery reporting, charging and NFC operation remain unverified on phones. The installer refuses a target boot image with an AVB footer.

## Previous OrangeFox release · [v6.18.0-spes-alpha.2][release]

> [!WARNING]
> **Test devices only.** This pre-release targets non-NFC `spes` with the SM5602 fuel gauge and board ID `0x40022`. It excludes `spesn` and other board IDs. Android and OrangeFox boot remain unverified on hardware. Switching to the modified slot could leave that slot unable to boot Android or recovery.

**Start with [Check.zip][check] alone.** The [alpha.2 device requirements][release] include an unlocked bootloader, at least 50% battery and 192 MiB free on the mounted `/data` partition. Verify each download against [SHA256SUMS][sums]. Run one ZIP at a time in OrangeFox with automatic recovery reinstallation off.

| Download | What it does |
| --- | --- |
| [Check.zip][check] | Checks the board and both slots, then rebuilds the target boot image in RAM. Writes no partitions. |
| [Install-Inactive.zip][install] | Saves and verifies a backup, replaces the kernel in the inactive `boot` partition and reads it back. |
| [Restore-Inactive.zip][restore] | Run from the original slot to verify the backup and restore the other slot’s `boot` partition. |

- **`STOP`** — Stay on the original slot. Save the message and ROM version for troubleshooting.
- **`CHECK PASSED`** — The boot image could be rebuilt in memory. Before testing the installer, back up both slots and personal data off the phone and verify you can return to the original slot from a computer.

The installer leaves the current slot selected and does not reboot. If you start on A, it writes only `boot_b` and saves the backup in `/data/spes-alpha2-boot_b/`. Keep `boot.img` and `state.bin` together. [See the alpha.2 restore instructions][release].

## What passed in alpha.2?

All [five kernel profiles][kernel-run] passed. The [OrangeFox test][zip-run] ran the three ARM64 updaters on a virtual disk in QEMU with simulated recovery properties. After restore, all six boot-related partitions matched their original contents byte for byte.

No Android ROM has been validated on a phone. Display, touch, storage, charging and radios still need device tests. The rear camera and unverified speaker amplifiers remain disabled. See [hardware status](docs/phone.md).

## See the results without building

1. Open [GitHub Actions](https://github.com/game6789y-wq/Kernel-6.18-redmi-note-11-4g-/actions/workflows/spes.yml) and select a successful run for the branch or commit you want.
2. Open a job and expand **Build and verify**. To read the log offline, download the matching ZIP under **Artifacts** on the run summary. Extract it and open `qemu.log`.
3. For a basic boot, look for `SPES PROBE | Linux 6.18 | initramfs reached`. For Android kernel tests, look for the `PASS` lines described in the [test guide](docs/testing.md).

| Profile | What the job checks | Artifact contents |
| --- | --- | --- |
| `kernel` | Checks the three DTBs, then boots the built kernel with a read-only virtual SCSI disk in QEMU | Kernel, DTB, config, patched sources and checksums under `release/` |
| `diagnostic-only` | Boots a small RAM-based test and checks v2 and v3 image contents | [Diagnostic images and checksums](docs/diagnostic.md), logs and config |
| `io-check` | Checks UFS and USB driver symbols and device-tree links, then boots without a disk | Logs and config |
| `graphics-check` | Checks the Adreno 610, display controller and panel definitions, then boots in QEMU | Logs and config |
| `android-check` | Checks Binder, SELinux, storage, touch and virtual radios. Exercises V4L2, ALSA, simulated dual SIM and LTE status, and RMNET | Logs and config |

Artifact names start with `spes-6.18-` followed by the profile. For example, download `spes-6.18-android-check` to inspect the Android kernel tests.

## Build locally

> [!CAUTION]
> **Do not flash raw kernel files or diagnostic images.** The diagnostic kernel requests a restart after 30 seconds and can cause a boot loop if installed on a phone.

Follow the [Debian 13 setup](docs/building.md). To build the [ARM64 kernel and source package](docs/kernel.md) from a fresh checkout, run the following command.

```bash
PROFILE=kernel bash build.sh
```

The kernel, DTB, configuration, patched source and checksums are in `linux-6.18/probe/release/`. Use the same checkout to [package and test the OrangeFox ZIPs](docs/building.md#package-and-test-the-orangefox-zips).

For the default `diagnostic-only` profile, run `bash build.sh` in a separate fresh checkout. Results go to `linux-6.18/probe/`. You can also [test the touchscreen decoder](docs/building.md#test-the-touchscreen-decoder-only) without building Linux.

## Find your way around

| Directory | What you’ll find |
| --- | --- |
| [`board/`](board/) | Pinned sources, SM6225 patches, camera support and the experimental FT3418 driver |
| [`scripts/`](scripts/) | Board preparation, kernel configuration and boot image packaging |
| [`recovery/`](recovery/) | OrangeFox updaters, ZIP packaging and install/restore tests |
| [`initramfs/`](initramfs/) | The minimal boot program and the Android test program that run inside QEMU |
| [`tests/`](tests/) | Profile checks, device-tree checks, a test disk generator and touchscreen tests |
| [`tools/`](tools/) | Read-only QMI status queries over QRTR |
| [`docs/`](docs/) | Build instructions, hardware limitations and help reading the logs |

Found a build problem? [Open an issue](https://github.com/game6789y-wq/Kernel-6.18-redmi-note-11-4g-/issues/new) with the commit, profile, first error and a link to the run. Remove personal identifiers from any device logs.

[release]: https://github.com/game6789y-wq/Kernel-6.18-redmi-note-11-4g-/releases/tag/v6.18.0-spes-alpha.2
[check]: https://github.com/game6789y-wq/Kernel-6.18-redmi-note-11-4g-/releases/download/v6.18.0-spes-alpha.2/spes-SM5602-6.18-alpha.2-OrangeFox-Check.zip
[install]: https://github.com/game6789y-wq/Kernel-6.18-redmi-note-11-4g-/releases/download/v6.18.0-spes-alpha.2/spes-SM5602-6.18-alpha.2-OrangeFox-Install-Inactive.zip
[restore]: https://github.com/game6789y-wq/Kernel-6.18-redmi-note-11-4g-/releases/download/v6.18.0-spes-alpha.2/spes-SM5602-6.18-alpha.2-OrangeFox-Restore-Inactive.zip
[sums]: https://github.com/game6789y-wq/Kernel-6.18-redmi-note-11-4g-/releases/download/v6.18.0-spes-alpha.2/SHA256SUMS
[kernel-run]: https://github.com/game6789y-wq/Kernel-6.18-redmi-note-11-4g-/actions/runs/51312480116
[zip-run]: https://github.com/game6789y-wq/Kernel-6.18-redmi-note-11-4g-/actions/runs/51315052444/job/158523745091
