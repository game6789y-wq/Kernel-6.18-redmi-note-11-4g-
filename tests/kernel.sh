#!/bin/bash
# Run inside the patched Linux source tree. Publish only explicitly listed files.
set -euo pipefail
root=$(realpath "$(dirname "$0")/..")
version=$(make -s kernelrelease)
test "$version" = 6.18.0-spes-alpha.4
grep -qx 'CONFIG_INITRAMFS_SOURCE=""' .config
grep -qx 'CONFIG_CMDLINE=""' .config
if grep -E '^CONFIG_(CMDLINE_FORCE|MAC80211_HWSIM|BT_HCIVHCI|SND_ALOOP|VIDEO_VIVID|DUMMY|SECURITY_SELINUX_DEVELOP)=[ym]' .config; then
 echo 'Test device, forced boot arguments or permissive development setting found' >&2
 exit 1
fi
dtbs=(arch/arm64/boot/dts/qcom/sm6225-xiaomi-{spes-max77729,spes-sm5602,spesn}.dtb)
dtb=${dtbs[1]}
test "$(fdtget "$dtb" / compatible)" = 'xiaomi,spes qcom,sm6225'
test "$(fdtget "$dtb" / model)" = 'Xiaomi Redmi Note 11 (SM5602)'
fdtlib=scripts/dtc/libfdt
gcc -Wall -Werror -I"$fdtlib" -I"$root/board/boot" "$root/tests/test-handoff.c" \
 "$fdtlib"/{fdt,fdt_ro,fdt_rw,fdt_sw,fdt_wip,fdt_addresses,fdt_empty_tree,fdt_strerror}.c -o test-handoff
python3 -B "$root/tests/boards.py" "${dtbs[@]}"
bus=/soc@0/geniqup@4ac0000
power=$bus/i2c@4a84000
test "$(fdtget "${dtbs[0]}" "$power/max77729@66" compatible)" = maxim,max77729
test "$(fdtget "${dtbs[0]}" "$power/sc8551-charger@65" status)" = disabled
test "$(fdtget "${dtbs[0]}" /soc@0/usb@4ef8800/usb@4e00000 dr_mode)" = peripheral
for node in /charger-policy "$power"/{sm5602@71,bq25890@6a,sc8551-charger@66,rt1711h@4e}; do
 if fdtget -p "${dtbs[0]}" "$node" >/dev/null 2>&1; then
  echo "Unexpected SM5602 power node on MAX77729 board: $node" >&2
  exit 1
 fi
done
test "$(fdtget "${dtbs[2]}" "$bus/i2c@4a90000" status)" = okay
test "$(fdtget "${dtbs[2]}" "$bus/i2c@4a90000/nfc@8" compatible)" = st,st21nfc
test "$(fdtget "${dtbs[2]}" "$bus/serial@4a90000" status)" = disabled
for tree in "${dtbs[@]}"; do
 test "$(fdtget "$tree" /soc@0/ufshc@4804000 status)" = okay
 test "$(fdtget "$tree" "$bus/i2c@4a88000/touchscreen@38" compatible)" = focaltech,fts
done
mkdir probe
source "$root/tests/io-nodes.sh"
source "$root/tests/graphics-nodes.sh"
source "$root/tests/wireless-nodes.sh"
source "$root/tests/phone-nodes.sh"
grep -E ' [tT] spes_fts_probe$' verify-symbols.txt | tee -a probe/symbols.txt

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cp arch/arm64/boot/Image.gz "${dtbs[@]}" probe/
gzip -dc probe/Image.gz > "$work/Image"
cmp "$work/Image" arch/arm64/boot/Image
scripts/extract-ikconfig "$work/Image" > probe/kernel.config
cmp probe/kernel.config .config
python3 - "$work/Image" "${dtbs[@]}" <<'PY'
import sys
with open(sys.argv[1], "rb") as f:
    f.seek(56)
    if f.read(4) != b"ARM\x64":
        raise SystemExit("Bad arm64 Image magic")
    f.seek(0)
    image = f.read()
    for name in sys.argv[2:]:
        with open(name, "rb") as dt:
            if dt.read() not in image:
                raise SystemExit(f"Missing {name} in arm64 Image")
        print("PASS release kernel contains", name)
PY

# Exercise the actual compressed release payload with an external RAM disk
# and a disposable read-only SCSI disk. QEMU supplies its own virtual DTB.
mkdir "$work/fs"
printf spes-scsi-gpt > "$work/fs/marker"
truncate -s 32M "$work/ext4"
mkfs.ext4 -q -F -d "$work/fs" "$work/ext4"
truncate -s 40M "$work/disk"
printf 'label: gpt\nstart=2048, size=65536, type=linux\n' | sfdisk "$work/disk"
dd if="$work/ext4" of="$work/disk" bs=1M seek=1 conv=notrunc status=none
"${CROSS_COMPILE}gcc" -Os -Wall -Werror -ffreestanding -nostdlib -static -fno-stack-protector \
 -Wl,--build-id=none -o "$work/init" "$root/tests/kernel-init.c"
printf 'dir /dev 0755 0 0\nnod /dev/console 0600 0 0 c 5 1\ndir /mnt 0755 0 0\nfile /init %s 0755 0 0\n' \
 "$work/init" | usr/gen_init_cpio -t 0 - | gzip -n > "$work/ramdisk.gz"
timeout 60 qemu-system-aarch64 -M virt -cpu cortex-a53 -m 768 -nodefaults -nographic \
 -serial stdio -no-reboot -kernel "$work/Image" -initrd "$work/ramdisk.gz" \
 -append 'console=ttyAMA0 panic=-1' -device virtio-scsi-device,id=scsi0 \
 -drive if=none,id=disk,file="$work/disk",format=raw,readonly=on \
 -device scsi-hd,drive=disk,bus=scsi0.0 -device virtio-rng-device \
 > probe/qemu.log 2>&1 || { tail -80 probe/qemu.log; exit 1; }
tail -30 probe/qemu.log
grep -F "Linux version $version " probe/qemu.log
grep -F 'PASS read-only ext4 on GPT /dev/sda1 via virtio-scsi' probe/qemu.log
if grep -E 'Kernel panic|Oops:|FAIL ' probe/qemu.log; then exit 1; fi

# No ramdisk, boot image, vendor firmware or unchecked driver variants.
mkdir probe/release
cp probe/{Image.gz,kernel.config} "${dtbs[@]}" probe/release/
cp "$root/docs/kernel.md" probe/release/README.md
mv "$root/spes-linux-source.tar.gz" probe/release/
{
 echo "Kernel $version"
 echo "Source commit ${GITHUB_SHA:-$(git -C "$root" rev-parse HEAD 2>/dev/null || echo local)}"
 for tree in "${dtbs[@]}"; do
  echo "Board $(fdtget "$tree" / model) $(fdtget -t x "$tree" / qcom,board-id)"
 done
 "${CROSS_COMPILE}gcc" --version | head -1
 grep -F "Linux version $version " probe/qemu.log
 grep -F 'PASS read-only ext4' probe/qemu.log
 cat probe/{audio,wireless,cellular,camera}.txt
} > probe/release/build.txt
cd probe/release
tar -tzf spes-linux-source.tar.gz > "$work/sources"
grep -Fx linux-6.18/drivers/input/touchscreen/spes-fts.c "$work/sources"
grep -Fx linux-6.18/COPYING "$work/sources"
sha256sum Image.gz sm6225-xiaomi-{spes-max77729,spes-sm5602,spesn}.dtb kernel.config spes-linux-source.tar.gz README.md build.txt > SHA256SUMS
sha256sum -c SHA256SUMS
cat SHA256SUMS
