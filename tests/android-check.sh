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
source "$root/tests/phone-nodes.sh"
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
# Only the vendor ramdisk supplies the mount points for the two stages.
printf "dir /sys 0755 0 0\n" > android.list
printf 'dir /binderfs 0755 0 0\ndir /selinux 0755 0 0\n' >> android.list
printf 'dir /system 0755 0 0\ndir /data 0755 0 0\n' >> android.list
fixtures=$(mktemp -d)
trap 'rm -rf "$fixtures"' EXIT
# Use a fresh disposable image and fixture key for each target. QEMU has
# no hardware key manager, so this never claims to validate a wrapped key.
exercise_android() (
set -euo pipefail
local target=$1 unit=512
local -a extra=()
if [[ $target == default-key ]]; then
 unit=4096
 extra=(-DTEST_DEFAULT_KEY)
fi
fixtures="$fixtures/$target"
mkdir "$fixtures"
# Only the temporary test programs receive the per-run dm-crypt key.
python3 -c 'import secrets; print("#define FIXTURE_KEY \"" + secrets.token_hex(64) + "\"")' > "$fixtures/crypt-fixture.h"
gcc -O2 -Wall -Werror -DFIXTURE_SECTOR="$unit" -I"$fixtures" "$root/tests/crypt-fixture.c" -lcrypto -o "$fixtures/crypt"
truncate -s 256M "$fixtures/data.img"
mkfs.f2fs -f -O encrypt "$fixtures/data.img"
"$fixtures/crypt" encrypt < "$fixtures/data.img" > "$fixtures/userdata.img"

build_guest() {
 "${CROSS_COMPILE}gcc" "${extra[@]}" -I"$fixtures" -Os -Wall -Werror -ffreestanding -nostdlib -static -fno-stack-protector \
  -Wl,--build-id=none -o "$2" "$root/initramfs/android/$1"
}
mkdir -p "$fixtures/root/bin"
build_guest android-init.c "$fixtures/root/bin/init"
gcc -O2 -Wall -Wextra -Werror -I"$root/tools" "$root/tests/test-radio.c" \
 "$root/tools/radio.c" -o "$fixtures/test-radio"
"$fixtures/test-radio" | tee -a probe/cellular.txt
"${CROSS_COMPILE}gcc" -Os -static -Wall -Wextra -Werror -I"$root/tools" \
 -DQEMU_RADIO "$root/tests/"{phone-guest,rmnet-guest,test-radio}.c \
 "$root/tools/radio.c" -o "$fixtures/root/bin/phone-test"
"${CROSS_COMPILE}gcc" -Os -static -Wall -Wextra -Werror \
 "$root/tools/"{spes-radio,radio}.c -o "$fixtures/spes-radio"
printf spes-ext4 > "$fixtures/root/proof"
truncate -s 64M "$fixtures/system.img"
mkfs.ext4 -q -F -b 4096 -d "$fixtures/root" "$fixtures/system.img"
python3 "$root/tests/verity-fixture.py" "$fixtures/system.img" "$fixtures/super.img" > "$fixtures/verity-fixture.h"
build_guest first-stage.c probe-init
usr/gen_init_cpio -t 0 "$root/initramfs/initramfs.list" | gzip -n > "$fixtures/generic.gz"
usr/gen_init_cpio -t 0 android.list | gzip -n > "$fixtures/vendor.gz"
check="$fixtures/unpacked"
bash "$root/scripts/package-v3.sh" "$fixtures/images" "$check" "$fixtures/generic.gz" "$fixtures/vendor.gz"
gzip -dc "$check/v3/kernel" > "$fixtures/Image"
cmp "$fixtures/Image" arch/arm64/boot/Image
# v3 loads the vendor ramdisk first and appends the generic ramdisk.
cat "$check/vendor/vendor_ramdisk" "$check/v3/ramdisk" > "$fixtures/combined.gz"
timeout 100 qemu-system-aarch64 -M virt -cpu cortex-a53 -m 768 -nodefaults -nographic \
 -drive if=none,id=sys,file="$fixtures/super.img",format=raw,readonly=on \
 -device virtio-blk-device,drive=sys \
 -drive if=none,id=userdata,file="$fixtures/userdata.img",format=raw \
 -device virtio-blk-device,drive=userdata -device virtio-rng-device \
 -serial stdio -no-reboot -kernel "$fixtures/Image" -initrd "$fixtures/combined.gz" \
 > probe/qemu.log 2>&1 || { tail -60 probe/qemu.log; exit 1; }
tail -40 probe/qemu.log
grep -F 'PASS V4L2 vivid YUYV frame' probe/qemu.log
grep -F 'PASS ALSA Loopback S16_LE playback and capture' probe/qemu.log
grep -F 'PASS QRTR simulated UIM SIM1 present SIM2 absent' probe/qemu.log
grep -F 'PASS QRTR simulated NAS LTE and WDS connected' probe/qemu.log
grep -F 'PASS RMNET mux 7 UDP transmit to dummy0' probe/qemu.log
grep -F 'PASS media and cellular test process' probe/qemu.log
grep -F 'PASS first stage mounted verified system' probe/qemu.log
grep -F 'PASS verified /system/bin/init running as PID 1' probe/qemu.log
grep -F "PASS dm-$target AES-256-XTS F2FS remount and readback" probe/qemu.log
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
# Check both layers independently. A grep I/O error is a test failure.
expect_absent() {
 if LC_ALL=C grep -aFq "$1" "$2"; then
  echo "Unexpected plaintext in ${2##*/}" >&2
  exit 1
 else
  test "$?" -eq 1
 fi
}
block_marker=SPES-DM-CRYPT-6.18-ROUNDTRIP
file_marker=SPES-FSCRYPT-V2-ROUNDTRIP-6.18
expect_absent "$block_marker" "$fixtures/userdata.img"
expect_absent "$file_marker" "$fixtures/userdata.img"
echo "PASS no plaintext markers on the raw dm-$target disk" | tee -a probe/storage.txt
"$fixtures/crypt" decrypt < "$fixtures/userdata.img" > "$fixtures/data.img"
LC_ALL=C grep -aFq "$block_marker" "$fixtures/data.img"
expect_absent "$file_marker" "$fixtures/data.img"
echo 'PASS only the control file is visible after block decryption' | tee -a probe/storage.txt
cp probe/qemu.log "probe/$target.log"
)
exercise_android crypt
exercise_android default-key
cp .config probe/kernel.config
