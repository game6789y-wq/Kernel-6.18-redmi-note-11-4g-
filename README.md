# Redmi Note 11 4G (spes) • Linux 6.18 bring-up

**Diagnostic images only. Do not flash these over Android or recovery.**
The target is Xiaomi spes with the SM5602 device tree. Battery variant,
bootloader behavior, panel and memory reservations have not been verified on a phone.
The kernel runs a standalone RAM-only test. It cannot mount Android partitions.
The init process prints a marker and requests a restart after 30 seconds.
Persistent installation could result in a reboot loop and loss of recovery access.

## Rebuild

Run `bash build.sh` in a clean checkout using the Debian 13 dependencies in
[the workflow](.github/workflows/spes.yml). Output goes to `linux-6.18/probe/`.
The build checks the kernel.org 6.18 tarball and all seven imported files by SHA-256.
Board files come from [GuidixX at b19df8dc](https://github.com/GuidixX/kernel_xiaomi_sm6225-mainline/tree/b19df8dc65fe015a18b626b634d0750d66b41c33).
The import includes DTS, clock bindings and the SM6225 GCC and TLMM drivers.
The build checks both probe functions in vmlinux and verifies their DT nodes.
The board uses RPM clocks over GLINK and PM6125 regulators. These providers
and the APCS mailbox must survive olddefconfig. The diagnostic command line
keeps unused regulators enabled while consumer drivers are missing.
QEMU cannot exercise these hardware paths.

## Test coverage

- Check the compiled DTB for xiaomi,spes and qcom,sm6225.
- Unpack both boot formats and compare kernel, ramdisk and DTB byte for byte.
- Boot the extracted kernel and ramdisk under QEMU virt with a Cortex-A53 CPU.
  The emulator supplies its own DTB. Look for `SPES PROBE | Linux 6.18 | initramfs reached`.
  This test does not execute the phone bootloader or validate the Xiaomi DTB.
- Run `sha256sum -c SHA256SUMS` inside the output directory to verify payloads.

## Image layout

The v3 boot and vendor_boot pair follows the header generation in the
[spes reference board configuration](https://github.com/Shaddowalker-26/android_device_xiaomi_spes/blob/lineage-24.0/BoardConfig.mk).
The vendor ramdisk is empty. The v2 image is a standalone container for laboratory
testing only. Its acceptance by the phone is unknown. Offsets are experimental.
There is no installer, AVB signing or matching Android DTBO in this output.

## Remaining Android work

Verify the exact ROM boot chain, DTBO and panel/battery variant. Validate GCC and TLMM on hardware. Test
SM6225 interconnect, UFS and USB on hardware and validate the graphics port.
Integrate Android policy, storage, encryption, vendor modules and the
matching first-stage init. Validate boot and recovery on physical hardware
before distributing any Android installer.

## I/O compile and boot check

Run `PROFILE=io-check bash build.sh` in a separate clean checkout. CI runs
all profiles independently. The I/O job builds a second kernel with SMMU,
the SM6115 interconnect providers named in the board DTS, UFS host and PHY,
USB2 peripheral mode and FunctionFS. The SM6225 PHY match follows
[the pinned board kernel](https://github.com/GuidixX/kernel_xiaomi_sm6225-mainline/blob/b19df8dc65fe015a18b626b634d0750d66b41c33/drivers/phy/qualcomm/phy-qcom-qmp-ufs.c)
which reuses the sm8150_ufsphy_cfg table. The HBA supply is explicitly
uncertain in the board source. Confirm it before any hardware experiment.

This job checks DT links and kernel symbols, then boots QEMU without a disk.
Block support is needed for UFS, but SCSI disk and generic access are disabled.
It exports logs and configuration only. No USB function is started. Real
link training, role switching, power rails and disk access remain untested.

## Graphics compile and boot check

Run `PROFILE=graphics-check bash build.sh` in a clean checkout. Only this
profile imports the three additional files in graphics.sha256 from the
same pinned board kernel. The patch adapts the DPU 6.10 VBIF layout to
Linux 6.18 and wires up MDSS, GPU and display clocks and the panel.
CI checks the four DSI data lanes, both endpoint links, the DSI PHY,
the A610 firmware path and linked symbols. It exports logs and config only.

QEMU virt has no corresponding display hardware. The board names a
Samsung S6E3FC variant with uncertain identification. Its 1080x2400
90 Hz mode and power sequence have not been verified. No firmware is
bundled. Confirm SM6225 speed bins before testing Adreno frequencies.
Touch input and Android graphics userspace are outside this check.

## Combined Android kernel check

Run `PROFILE=android-check bash build.sh` in a clean checkout. This builds
one kernel with the I/O and graphics drivers plus GENI I2C, GPI DMA,
evdev, Binder and SELinux. It runs both hardware description checks on
the same DTB and verifies linked symbols in the same vmlinux.

The QEMU-only PID 1 mounts selinuxfs and binderfs, reads the enforcing
flag and calls BINDER_VERSION on binder, hwbinder and vndbinder. No
Android policy, framework, vendor services or firmware are loaded.
Only generated VirtIO test disks are attached. No phone image is exported.
Its logs and config are in the android-check artifact.

The FocalTech node on I2C2 at 0x38 declares GPIO 80 for the IRQ and
GPIO 89 in interrupts. Pin control selects GPIO 80. The build records
the mismatch in touch.txt without overriding the board or enabling the
vendor touch driver. Confirm the wiring against a known working spes
DTB or a device IRQ trace before physical testing.

The experimental spes-fts driver in android-check follows the GPIO-based
IRQ selection in the [board driver](https://github.com/GuidixX/kernel_xiaomi_sm6225-mainline/blob/b19df8dc65fe015a18b626b634d0750d66b41c33/drivers/input/touchscreen/ft3418_i2c/focaltech_core.c).
It only binds on spes at 0x38 if an already powered chip reports 0x5452.
It does not initialize power, update firmware or support suspend/resume.
The GPIO choice is provisional. The conflicting interrupts property is
preserved. Run `gcc -Wall -Werror test-fts.c -o test-fts && ./test-fts`
for synthetic input tests. They do not establish that the panel responds.

If an IRQ arrives while contacts are active and the report is unreadable
or malformed, the threaded handler makes up to two immediate rereads.
The first valid report wins. Three failures release all slots, which can
interrupt a real gesture during a bus fault. Idle errors are ignored.
The host tests simulate these cases. This does not recover a missing IRQ
or confirm that the controller supplies fresh data on a reread.

### Storage tests in android-check

The [spes reference fstab](https://github.com/Shaddowalker-26/android_device_xiaomi_spes/blob/7faa95331c85ee9568752ce40bb66f9df4d22c5d/init/fstab.qcom)
marks system as a logical ext4 partition for first-stage mount and
uses F2FS for userdata. CI attaches two disposable VirtIO disks.

The read-only disk models the kernel side of
[Android dynamic partitions](https://source.android.com/docs/core/ota/dynamic_partitions/implement).
The host splits the ext4 fixture at 32 MiB and inserts a 1 MiB gap
filled with 0xa5. PID 1 joins the two extents with dm-linear, stacks
dm-verity on top and mounts the verified ext4 filesystem. It checks
a file and reads 8 KiB across the split through both mappings. The
extent table is generated during the build. This fixture contains no
Android LP metadata and does not test slot selection or Android init.

The host includes one extra block beyond ext4 in the SHA-256 tree and
then changes its first byte. PID 1 must read the altered byte through
dm-linear and get EIO for the same block through dm-verity. A kernel
corruption message for block 16384 is expected. The test uses a local
root digest without AVB.

On the writable F2FS disk, PID 1 applies a v2 fscrypt policy with
AES-256-XTS, AES-256-CTS and IV_INO_LBLK_64, writes a marker and
remounts F2FS. Plaintext lookup must fail until the test key is
restored. The host scans the raw F2FS disk for the plaintext marker
and removes the fixtures after the test.

The fixed software key is for synthetic test data only. The kernel includes
UFS crypto, Qualcomm ICE, dm-crypt and dm-verity, but QEMU does not test
the phone's wrappedkey_v0 path, metadata encryption, AVB or vendor keys.
SCSI disk access stays disabled. Do not use this to mount real userdata.

### WCN3990 connectivity in android-check

The combined profile adds ath10k SNOC, Qualcomm GENI UART and Bluetooth
serdev, plus the PAS, GLINK, QRTR and QMI dependencies. The imported Wi-Fi
node spells the Linux clocks property in the singular. wireless.patch fixes
the spelling after checksum verification and retains RPM_SMD_RF_CLK2.
Confirm this clock choice and the shared memory reservation on the device.

CI verifies the clock, shared memory, power supplies, 12 Wi-Fi interrupts
and linked probe functions. The isolated QEMU guest checks two mac80211_hwsim
interfaces, opens a QRTR socket and verifies that creating a virtual Bluetooth
controller changes the HCI list from empty to hci0 with a matching sysfs
entry. The create reply is checked when available. A raw controller can
flush the queue during setup, so the read is nonblocking. These virtual drivers are test fixtures only.
No over-the-air operation, pairing or firmware loading is tested.

The board uses an XIAOMI/SPESN path for MPSS. The firmware path in
wireless.txt is unverified for spes. No modem, Wi-Fi or Bluetooth firmware
is bundled. Use a matching firmware set and verify power and clock routing
before drawing conclusions about real connectivity.
