# Linux 6.18.0-spes-alpha.2 for Redmi Note 11 4G

**Developer pre-release for Xiaomi `spes` (SM6225, SM5602 board). Do not flash these files.** Boot and recovery on a physical phone are unverified. The raw build files below are for development. The separate OrangeFox packages have their own device checks.

**สำหรับนักพัฒนา ห้ามแฟลชลงเครื่อง** ยังไม่ได้ยืนยันการบูตหรือการกู้คืนบนโทรศัพท์จริง ห้ามนำไฟล์ดิบในชุดนี้ไปเขียนทับพาร์ทิชันบูต

## Files

- `Image.gz` contains the compressed arm64 Linux kernel. It accepts bootloader arguments and an external ramdisk. The 30-second diagnostic program is absent.
- `sm6225-xiaomi-spes-sm5602.dtb` describes the target board. The same board tree is linked into the kernel for compatible SM5602 firmware. The kernel imports the bootloader RAM map, reserved regions, kernel arguments and initrd locations without modifying vendor_boot or dtbo.
- `kernel.config` is the configuration extracted from the built image.
- `spes-linux-source.tar.gz` contains the complete patched Linux tree, including COPYING and LICENSES. The repository contains the build scripts, patches and tests.
- `build.txt` records the source revision, compiler, virtual disk check and hardware limitations.

Download all six files and `SHA256SUMS` to one directory and run `sha256sum -c SHA256SUMS` there.

## Verification and limitations

The build checks the board DTB and linked drivers, decompresses the published kernel, compares it with the raw arm64 Image, and checks the embedded configuration. QEMU boots those kernel bytes with a temporary external test program and its own device tree. It reads a marker from a read-only ext4 partition on a GPT disk through virtio-scsi and the SCSI disk driver.

This tests the block layer. Physical UFS, bootloader, DTBO, display, touch IRQ, charging, thermals, Wi-Fi, modem, audio and camera still require device work. The rear camera and unverified speaker amplifiers stay disabled. Use the exact board revision when checking firmware paths. Xiaomi firmware, Android userspace, matching vendor modules, an Android ramdisk and AVB integration are outside this release. No daily-use or stock ROM compatibility is claimed.

## Rebuilding

Use the build dependencies in `docs/building.md` from the tagged repository. Run `PROFILE=kernel bash build.sh` in a clean checkout for the full build and checks. For an offline source build with the cross-toolchain already installed, use the downloaded source and config in an empty directory.

```bash
tar -xzf spes-linux-source.tar.gz
cp kernel.config linux-6.18/.config
cd linux-6.18
export ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-
make olddefconfig
make -j"$(nproc)" Image.gz qcom/sm6225-xiaomi-spes-sm5602.dtb
```
