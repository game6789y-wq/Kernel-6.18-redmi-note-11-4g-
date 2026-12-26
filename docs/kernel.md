# Linux 6.18.0-spes-alpha.3 for Redmi Note 11 4G

**Developer build for Xiaomi `spes` and `spesn` (SM6225). Do not flash these files.** Boot and recovery on a physical phone are unverified. The raw build files below are for development. Use the matching development branch for the recovery tools. The older alpha.2 ZIPs only target one board.

**สำหรับนักพัฒนา ห้ามแฟลชลงเครื่อง** ยังไม่ได้ยืนยันการบูตหรือการกู้คืนบนโทรศัพท์จริง ห้ามนำไฟล์ดิบในชุดนี้ไปเขียนทับพาร์ทิชันบูต

## Files

- `Image.gz` contains the compressed arm64 Linux kernel. It accepts bootloader arguments and an external ramdisk. The 30-second diagnostic program is absent.
- The kernel embeds the same three device trees supplied with this build. It selects one using firmware identity and hardware nodes. It imports the bootloader RAM map, reserved regions, kernel arguments and initrd locations without modifying vendor_boot or dtbo.
- `kernel.config` is the configuration extracted from the built image.
- `spes-linux-source.tar.gz` contains the complete patched Linux tree, including COPYING and LICENSES. The repository contains the build scripts, patches and tests.
- `build.txt` records the source revision, compiler, virtual disk check and hardware limitations.

| Firmware board | Variant | Compiled tree |
| --- | --- | --- |
| `0x20022` | spes with MAX77729 | `sm6225-xiaomi-spes-max77729.dtb` |
| `0x40022` | spes with SM5602 | `sm6225-xiaomi-spes-sm5602.dtb` |
| `0x30022` | spesn with SM5602 and ST21NFC | `sm6225-xiaomi-spesn.dtb` |

The MAX77729 tree removes the SM5602 power path and limits USB to peripheral mode. The NFC tree assigns serial engine 4 to I2C. Charging, battery reporting and NFC operation still require driver and hardware validation.

Download the kernel files above and `SHA256SUMS` to one directory and run `sha256sum -c SHA256SUMS` there.

## Verification and limitations

The build checks all three board DTBs and linked drivers, decompresses the published kernel, compares it with the raw arm64 Image, and checks the embedded configuration. QEMU boots those kernel bytes with a temporary external test program and its own device tree. It reads a marker from a read-only ext4 partition on a GPT disk through virtio-scsi and the SCSI disk driver.

This tests the block layer. Physical UFS, bootloader, DTBO, display, touch IRQ, charging, thermals, Wi-Fi, modem, audio and camera still require device work. The rear camera and unverified speaker amplifiers stay disabled. Use the exact board revision when checking firmware paths. Xiaomi firmware, Android userspace, matching vendor modules, an Android ramdisk and AVB integration are outside this release. No daily-use or stock ROM compatibility is claimed.

## Rebuilding

Use the build dependencies in `docs/building.md` from the tagged repository. Run `PROFILE=kernel bash build.sh` in a clean checkout for the full build and checks. For an offline source build with the cross-toolchain already installed, use the downloaded source and config in an empty directory.

```bash
tar -xzf spes-linux-source.tar.gz
cp kernel.config linux-6.18/.config
cd linux-6.18
export ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-
make olddefconfig
make -j"$(nproc)" Image.gz qcom/sm6225-xiaomi-{spes-max77729,spes-sm5602,spesn}.dtb
```
