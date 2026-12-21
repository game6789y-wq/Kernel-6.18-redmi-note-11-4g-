#!/bin/bash
set -euo pipefail
root=$(realpath "$(dirname "$0")/..")
test "$(make -s kernelrelease)" = 6.18.0-spes-io-check
! grep -Eq '^CONFIG_(BLK_DEV_SD|CHR_DEV_SG|BLK_DEV_BSG|SCSI_UFS_BSG)=[ym]' .config || exit 1
dtb=arch/arm64/boot/dts/qcom/sm6225-xiaomi-spes-sm5602.dtb
test "$(fdtget "$dtb" / compatible)" = 'xiaomi,spes qcom,sm6225'
mkdir probe
source "$root/tests/io-nodes.sh"
"${CROSS_COMPILE}gcc" -nostdlib -static -Wl,--build-id=none -o probe-init "$root/initramfs/init.S"
usr/gen_init_cpio -t 0 "$root/initramfs/initramfs.list" | gzip -n > io-initramfs.gz
timeout 50 qemu-system-aarch64 -M virt -cpu cortex-a53 -m 512 -nodefaults -nographic \
 -serial stdio -no-reboot -kernel arch/arm64/boot/Image -initrd io-initramfs.gz > probe/qemu.log 2>&1
grep -F 'SPES PROBE | Linux 6.18 | initramfs reached' probe/qemu.log
cp .config probe/kernel.config
