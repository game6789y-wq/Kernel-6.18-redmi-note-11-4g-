#!/bin/bash
set -euo pipefail
root=$(realpath "$(dirname "$0")/..")
test "$(make -s kernelrelease)" = 6.18.0-spes-android-check
if grep -Eq '^CONFIG_(BLK_DEV_SD|CHR_DEV_SG|BLK_DEV_BSG|SCSI_UFS_BSG|SECURITY_SELINUX_DEVELOP)=[ym]' .config; then
 echo "Unexpected disk, passthrough or SELinux development option" >&2
 exit 1
fi
dtb=arch/arm64/boot/dts/qcom/sm6225-xiaomi-spes-sm5602.dtb
test "$(fdtget "$dtb" / compatible)" = 'xiaomi,spes qcom,sm6225'
mkdir probe
source "$root/tests/io-nodes.sh"
source "$root/tests/graphics-nodes.sh"
source "$root/tests/wireless-nodes.sh"
for sym in geni_i2c_probe gpi_probe spes_fts_probe; do
 grep -E " [tT] $sym$" verify-symbols.txt | tee -a probe/symbols.txt
done
bus=/soc@0/geniqup@4ac0000/i2c@4a88000
touch=$bus/touchscreen@38
test "$(fdtget "$dtb" "$bus" status)" = okay
check_compat "$touch" focaltech,fts
test "$(fdtget -t x "$dtb" "$touch" reg)" = 38
test "$(fdtget "$dtb" "$touch" focaltech,display-coords)" = '0 0 1080 2400'
gpio=$(fdtget "$dtb" "$touch" focaltech,irq-gpio)
irq=$(fdtget "$dtb" "$touch" interrupts)
read -r controller pin flags <<< "$gpio"
read -r line trigger <<< "$irq"
test "$pin" = 80 && test "$flags" = 1 || exit 1
test "$controller" = "$(fdtget "$dtb" /soc@0/pinctrl@500000 phandle)"
test "$(fdtget "$dtb" "$touch" focaltech,max-touch-number)" = 10
./test-fts | tee probe/decoder.txt
{
 echo "FocalTech GPIO $pin, interrupt $line"
 if [[ $pin != "$line" ]]; then
  echo "IRQ mismatch. Experimental driver uses focaltech,irq-gpio."
 fi
} | tee probe/touch.txt
cp "$root/initramfs/initramfs.list" android.list
printf "dir /sys 0755 0 0\n" >> android.list
printf 'dir /binderfs 0755 0 0\ndir /selinux 0755 0 0\n' >> android.list
printf 'dir /system 0755 0 0\ndir /data 0755 0 0\n' >> android.list
fixtures=$(mktemp -d)
trap 'rm -rf "$fixtures"' EXIT
mkdir "$fixtures/root"
printf spes-ext4 > "$fixtures/root/proof"
truncate -s 64M "$fixtures/system.img"
mkfs.ext4 -q -F -b 4096 -d "$fixtures/root" "$fixtures/system.img"
python3 "$root/tests/verity-fixture.py" "$fixtures/system.img" "$fixtures/super.img" > "$fixtures/verity-fixture.h"
"${CROSS_COMPILE}gcc" -I"$fixtures" -Os -Wall -Werror -ffreestanding -nostdlib -static -fno-stack-protector \
 -Wl,--build-id=none -o probe-init "$root/initramfs/android/android-init.c"
truncate -s 256M "$fixtures/data.img"
mkfs.f2fs -f -O encrypt "$fixtures/data.img"
usr/gen_init_cpio -t 0 android.list | gzip -n > android-initramfs.gz
timeout 60 qemu-system-aarch64 -M virt -cpu cortex-a53 -m 768 -nodefaults -nographic \
 -drive if=none,id=sys,file="$fixtures/super.img",format=raw,readonly=on \
 -device virtio-blk-device,drive=sys \
 -drive if=none,id=userdata,file="$fixtures/data.img",format=raw \
 -device virtio-blk-device,drive=userdata -device virtio-rng-device \
 -serial stdio -no-reboot -kernel arch/arm64/boot/Image -initrd android-initramfs.gz \
 > probe/qemu.log 2>&1 || { tail -60 probe/qemu.log; exit 1; }
tail -16 probe/qemu.log
grep -F "PASS mac80211_hwsim wlan0 and wlan1" probe/qemu.log
grep -F "PASS Qualcomm IPC Router socket" probe/qemu.log
grep -F "PASS Bluetooth VHCI device enumeration" probe/qemu.log
grep -F 'PASS selinuxfs enforce=1' probe/qemu.log
grep -F 'PASS binder hwbinder vndbinder protocol=8' probe/qemu.log
grep -F 'PASS dm-linear verified read across two system extents' probe/qemu.log
grep -F 'PASS dm-verity rejected modified block with EIO' probe/qemu.log
grep -F 'PASS ext4 read-only fixture through dm-verity' probe/qemu.log
grep -F 'PASS F2FS plaintext lookup blocked without key' probe/qemu.log
grep -F 'PASS F2FS fscrypt v2 AES-256-XTS/CTS remount and readback' probe/qemu.log
if LC_ALL=C grep -aFq 'SPES-FSCRYPT-V2-ROUNDTRIP-6.18' "$fixtures/data.img"; then
 echo "Unexpected plaintext in F2FS image" >&2
 exit 1
else
 test "$?" -eq 1
fi
echo 'PASS no plaintext marker on the raw F2FS disk' | tee probe/storage.txt
cp .config probe/kernel.config
