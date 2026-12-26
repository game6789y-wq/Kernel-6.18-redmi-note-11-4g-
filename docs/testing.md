# What the tests cover

[Project overview](../README.md) · [ภาษาไทย](README.th.md) · [Build guide](building.md) · [Diagnostic files](diagnostic.md)

The build checks the Xiaomi device tree and compiled drivers on the host. QEMU then boots Linux on a virtual Cortex-A53 machine with its own device tree. The two stages answer different questions. A driver can be present in the kernel while the phone’s wiring, power sequence or firmware remains unverified.

## Read a run

Every profile writes `qemu.log` and `kernel.config` to `linux-6.18/probe/`. The same files are in the corresponding GitHub Actions artifact. The three driver profiles also include `nodes.txt` and `symbols.txt` for the device-tree and linked-symbol checks.

| Evidence | What it establishes |
| --- | --- |
| `SPES PROBE \| Linux 6.18 \| initramfs reached` | The default, I/O or graphics kernel reached the [minimal init program](../initramfs/init.S). A restart after 30 seconds is expected. |
| `PASS verified /system/bin/init running as PID 1` | The test program on the verified system partition replaced the initramfs program and retained the system mount. |
| `PASS binder hwbinder vndbinder protocol=8` | All three Binder interfaces answered a version request. |
| `PASS selinuxfs enforce=1` | The guest read the enforcing flag. No Android policy was loaded. |
| `PASS dm-linear verified read across two system extents` | The guest read verified data across a gap in the virtual disk. |
| `PASS dm-verity rejected modified block with EIO` | The deliberately altered block was rejected. A corruption message for block 16384 is expected in this test. |
| `PASS dm-crypt AES-256-XTS F2FS remount and readback` | The control file outside the fscrypt directory survived a remount through the encrypted block mapping. |
| `PASS F2FS plaintext lookup blocked without key` | The guest could not look up the file by its original name after remounting without the key. A separate readback check runs after the key is restored. |
| `PASS Bluetooth VHCI device enumeration` | The virtual controller appeared in both the HCI list and sysfs. |

Read the [camera, audio and cellular guide](phone.md) for the V4L2, ALSA, QRTR and RMNET results and the limits of each check. The `android-check` artifact also has `decoder.txt`, `touch.txt`, `storage.txt` and `wireless.txt`. These separate host-side checks and device-tree findings from runtime messages.

## Shared board support

[build.sh](../build.sh) checks the Linux 6.18 archive with SHA-256. The [board preparation script](../scripts/board.sh) imports the [seven board files](../board/board.sha256) from [GuidixX’s pinned SM6225 kernel](https://github.com/GuidixX/kernel_xiaomi_sm6225-mainline/tree/b19df8dc65fe015a18b626b634d0750d66b41c33) and verifies them before patching. Both the graphics and Android profiles also import [three graphics files](../board/graphics.sha256). The Android profile imports the [S5KJN1 driver](../board/camera.sha256) from the same pinned revision.

The target device tree must declare `xiaomi,spes` and `qcom,sm6225`. The board uses the SM6225 global clock controller (GCC), TLMM pin control, RPM clocks over GLINK, PM6125 regulators and the APCS mailbox. [Kernel configuration checks](../scripts/configure.sh) ensure the required drivers survive `olddefconfig`. The diagnostic command line keeps unused regulators enabled while some consumers are missing.

### Board selection in alpha.3

Only the `kernel` profile builds the [three board DTBs](kernel.md) and embeds them in one Image. The other four profiles keep the SM5602 reference tree. The shared [selector](../board/boot/spes-fdt.h) checks the SoC list, board ID, I2C bus and chip addresses, touch controller, UFS and NFC wiring. A zero root board ID can occur when a bootloader merges an overlay. In that case the complete hardware layout must still match. Neither the device name nor the overlay index is sufficient.

[Host tests](../tests/boards.py) use synthetic firmware inputs and all three compiled destination trees. They exercise two RAM banks, reserved regions and initrd handoff. Each of the six cross-board combinations must fail. Missing touch data, an unknown SoC, an unexpected charge-pump bus or conflicting gauge and NFC identities must also fail.

[Recovery tests](../recovery/test.py) exercise both slots for each board on regular files. A second test in QEMU uses the packaged ARM64 programs, simulated live trees for all three boards and a virtual GPT disk. This establishes the selection and rollback behavior. It cannot verify a physical fuel gauge, charging controller, NFC service or Android boot.

### Diagnostic images

The [packaging scripts](../scripts/package.sh) unpack the v2 image and [v3 image pair](../scripts/package-v3.sh) and compare the kernel, ramdisk and DTB with the build outputs. QEMU boots the extracted kernel and ramdisk. The test checks the image contents without running the Xiaomi bootloader.

The v3 header choice follows the [reference board configuration](https://github.com/Shaddowalker-26/android_device_xiaomi_spes/blob/7faa95331c85ee9568752ce40bb66f9df4d22c5d/BoardConfig.mk). In this diagnostic pair the vendor ramdisk is empty. Acceptance of v2 and the experimental offsets on a phone is unknown. See [the archive guide](diagnostic.md) for filenames and checksum verification.

### Inspect a v3 boot pair

Both `diagnostic-only` and `android-check` write `layout.txt`. The [layout check](../tests/boot_layout.py) reads both headers and checks page-rounded section lengths against the files and the reference limits (128 MiB for boot, 96 MiB for vendor_boot). Generated images must end at the last padded section. The kernel address matches the reference. The experimental ramdisk and tags addresses differ. The reference targets Linux 4.19, so the check reports differences without changing the 6.18 load addresses.

To inspect local copies of a matching ROM pair, run the following from the repository root. The command only reads the headers and file sizes. It reports any trailing bytes, including possible padding or signing data. It cannot authenticate the images, establish that they belong together or verify that the bootloader can load them.

```bash
python3 tests/boot_layout.py /path/to/boot.img /path/to/vendor_boot.img
```

### I/O and display

- [I/O checks](../tests/io-nodes.sh) cover SMMU and SM6115 interconnect dependencies, the UFS host and PHY, USB2 peripheral mode and FunctionFS. The [UFS patch](../board/patches/ufs.patch) follows the [board kernel](https://github.com/GuidixX/kernel_xiaomi_sm6225-mainline/blob/b19df8dc65fe015a18b626b634d0750d66b41c33/drivers/phy/qualcomm/phy-qcom-qmp-ufs.c) in reusing `sm8150_ufsphy_cfg`. The HBA supply remains uncertain. The I/O guest boots without a disk, and no USB function starts. Link training, role switching, power rails and real storage access need verification.
- [Graphics checks](../tests/graphics-nodes.sh) cover the Adreno 610 firmware path, display clocks, four DSI data lanes, both endpoint links, the DSI PHY and linked drivers. The [graphics patch](../board/patches/graphics.patch) adapts the DPU 6.10 VBIF layout. The Samsung S6E3FC panel identification, 1080 × 2400 mode at 90 Hz, panel power sequence and SM6225 speed bins are unconfirmed. No GPU firmware is bundled.

## Android kernel tests

The [combined profile](../tests/android-check.sh) checks the I/O and graphics drivers in one kernel alongside GENI I2C, GPI DMA, evdev, Binder and SELinux. For this profile the build creates a temporary v3 pair and compares the unpacked kernel, both ramdisks and DTB byte for byte. The vendor ramdisk supplies the mount points. The generic ramdisk supplies `/init` and the console. QEMU uses the extracted kernel with the vendor ramdisk followed by the generic ramdisk, and still supplies its own DTB. The temporary images are deleted.

The [first stage](../initramfs/android/first-stage.c) mounts devtmpfs, identifies the two VirtIO disks by their generated sizes and mounts verified ext4 at `/system`. It then calls `execve` on `/system/bin/init`. The [second stage](../initramfs/android/android-init.c) checks that it is PID 1 and can read the system proof file. Both executables are small, static test programs. The image contains no AOSP init, Android fstab parser or SELinux policy transition.

The second stage mounts selinuxfs and binderfs, reads the enforcing flag and calls `BINDER_VERSION` on all three devices. The guest runs without the Android framework, vendor services or phone firmware.

### Touch input

The FT3418 node on I2C2 at `0x38` names GPIO 80 in `focaltech,irq-gpio` and GPIO 89 in `interrupts`. Pin control selects GPIO 80. The build records the discrepancy in `touch.txt`. The [experimental driver](../board/touchscreen/spes-fts.c) follows the GPIO selection of the [board driver](https://github.com/GuidixX/kernel_xiaomi_sm6225-mainline/blob/b19df8dc65fe015a18b626b634d0750d66b41c33/drivers/input/touchscreen/ft3418_i2c/focaltech_core.c) and preserves the conflicting property.

The driver binds only on `spes` at that address when an already powered chip reports `0x5452`. Power initialization, firmware updates and suspend/resume are outside its scope. Confirm the IRQ against a working device tree or trace.

The [host tests](../tests/test-fts.c) exercise ten touch slots. When a contact is active, a failed or malformed report gets up to two immediate retries. The first valid report wins. Three failures release all slots, which can interrupt a real gesture. Idle errors are ignored. These tests cannot confirm fresh data on a reread or recover a missing IRQ.

### Storage

The [reference fstab](https://github.com/Shaddowalker-26/android_device_xiaomi_spes/blob/7faa95331c85ee9568752ce40bb66f9df4d22c5d/init/fstab.qcom) describes logical ext4 system partitions, ext4 metadata and F2FS userdata. The [storage test](../initramfs/android/storage-test.h) uses two disposable VirtIO disks. SCSI disk and passthrough access stay disabled.

- **System.** The [fixture generator](../tests/verity-fixture.py) splits a 64 MiB ext4 filesystem at 32 MiB, inserts a 1 MiB gap filled with `0xa5` and adds a test block and a SHA-256 tree. The [guest](../initramfs/android/verity-test.h) joins the extents with dm-linear, mounts ext4 through dm-verity, checks a file and reads 8 KiB across the split. It must read an altered byte below verity and receive `EIO` above it. The generated table models the kernel side of [dynamic partitions](https://source.android.com/docs/core/ota/dynamic_partitions/implement). Android LP metadata, slot selection and AVB are outside this test.
- **Userdata.** A [host helper](../tests/crypt-fixture.c) uses OpenSSL to encrypt a fresh 256 MiB F2FS image for each run. The guest opens a writable dm-crypt mapping using AES-256-XTS with plain64 and 512-byte sectors. It writes a control file and a second file under an fscrypt v2 policy with AES-256-XTS, AES-256-CTS and `IV_INO_LBLK_64`. After remount, only the control file should be readable until the fscrypt key is restored.

The host checks that neither marker appears on the raw userdata disk. After decrypting only the block layer, it must find the control marker and still find no fscrypt marker. See `storage.txt` for both checks. The per-run block key is built into the temporary test executable. The file key is deterministic. Both are for disposable fixtures only. The build removes the temporary images and exports no keys.

UFS crypto and Qualcomm ICE are compiled in. This test does not implement Android vold, hardware-wrapped keys or the phone’s metadata encryption setup.

### Wi-Fi and Bluetooth

The [WCN3990 checks](../tests/wireless-nodes.sh) cover clock and memory links, power supplies, 12 Wi-Fi interrupts and linked functions. The kernel includes ath10k SNOC, Qualcomm GENI UART, Bluetooth serdev, PAS, GLINK, QRTR and QMI. The [wireless patch](../board/patches/wireless.patch) corrects the singular clock property while keeping `RPM_SMD_RF_CLK2`.

The [guest](../initramfs/android/wireless-test.h) checks two virtual `mac80211_hwsim` interfaces, opens a QRTR socket and creates a virtual Bluetooth controller. The HCI list must change from empty to `hci0` with a matching sysfs entry. The controller can flush its creation reply, so the read is nonblocking and the reply is checked when available.

The MPSS firmware path contains `XIAOMI/SPESN`. Confirm the path for `spes`, the clock selection and the shared memory reservation. No modem, Wi-Fi or Bluetooth firmware is bundled. Real radio traffic and pairing remain untested.

## Before an Android release

Confirm the exact board and battery variant, boot chain, DTBO and memory reservations. Validate clocks, pin control, power, display, input, storage, USB, cameras, microphones, speakers, SIM detection, registration and mobile data on the phone. Android still needs matching first-stage init, vendor modules, firmware, policy and storage integration. Boot and recovery both need physical testing before releasing an installer.
