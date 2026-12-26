#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Argument is linux-6.18/probe/release from PROFILE=kernel or the CI artifact.
set -euo pipefail
root=$(realpath "$(dirname "$0")/..")
kernel=$(realpath "$1")
dest=$(realpath -m "$2")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
(cd "$kernel" && sha256sum -c --strict SHA256SUMS)
grep -Fx 'Kernel 6.18.0-spes-alpha.3' "$kernel/build.txt"
mkdir "$dest"
boards=(sm6225-xiaomi-{spes-max77729,spes-sm5602,spesn}.dtb)
cp "$kernel"/{Image.gz,kernel.config,build.txt,README.md,spes-linux-source.tar.gz} "$dest/"
for board in "${boards[@]}"; do
 cp "$kernel/$board" "$dest/"
 cp "$kernel/$board" "$work/"
done
cp "$root/docs/OrangeFox.md" "$dest/"
cd "$work"
cp "$dest/OrangeFox.md" .
cp "$kernel/Image.gz" .
python3 - "${boards[@]}" <<'PYCODE'
import gzip, sys
from pathlib import Path
image = gzip.decompress(Path('Image.gz').read_bytes())
for arg in sys.argv[1:]:
    dtb = Path(arg).read_bytes()
    if not dtb.startswith(b'\xd0\x0d\xfe\xed') or dtb not in image:
        raise SystemExit('Wrong kernel or DTB: ' + arg)
PYCODE
tar -xzf "$kernel/spes-linux-source.tar.gz" linux-6.18/scripts/dtc/libfdt linux-6.18/arch/arm64/kernel/spes-fdt.h
cmp "$root/board/boot/spes-fdt.h" linux-6.18/arch/arm64/kernel/spes-fdt.h
lib=linux-6.18/scripts/dtc/libfdt
python3 -B "$root/recovery/package.py" header
# Production files have no fixture paths. Only the host test helpers have a
# regular-file backend. QEMU then executes the actual static arm64 files.
args=(-Os -Wall -Wextra -Werror -I. -I"$root/board/boot" -I"$lib" "$root/recovery/updater.c"
      "$lib"/{fdt,fdt_ro,fdt_rw,fdt_sw,fdt_wip,fdt_addresses,fdt_empty_tree,fdt_strerror}.c)
for kind in CHECK INSTALL RESTORE; do
 gcc -DMODE="$kind" -DFIXTURES "${args[@]}" -lcrypto -o "sim-$kind"
 aarch64-linux-gnu-gcc -static -s -idirafter /usr/include/aarch64-linux-gnu -idirafter /usr/include -DMODE="$kind" "${args[@]}" -L/usr/lib/aarch64-linux-gnu -lcrypto -o "arm-$kind"
 aarch64-linux-gnu-readelf -h "arm-$kind" | grep -F AArch64
 if aarch64-linux-gnu-readelf -l "arm-$kind" | grep -q INTERP; then exit 1; fi
done
python3 -B "$root/recovery/package.py" "$dest"
python3 -Bu "$root/recovery/test.py" "$dest"
python3 -Bu "$root/recovery/test.py" "$dest" --vm
mkdir -p ram/{data,dev,sysfs,system/bin,tmp}
aarch64-linux-gnu-gcc -static -s -Wall -Wextra -Werror -Os "$root/recovery/guest.c" -o ram/init
(cd ram && find . -print0 | cpio --null -o --format=newc) | gzip -1n > ramdisk.gz
gzip -dc Image.gz > Image
# Compare GPT, every boot, vendor_boot and dtbo partition before and after.
part_hash() { head -c $((497 * 1024 * 1024)) recovery-disk.img | sha256sum; }
before=$(part_hash)
timeout 250 qemu-system-aarch64 -M virt -cpu cortex-a53 -m 1536 -nodefaults -nographic \
 -serial stdio -no-reboot -kernel Image -initrd ramdisk.gz \
 -append 'console=ttyAMA0 panic=-1' -device virtio-scsi-device,id=scsi0 \
 -drive if=none,id=disk,file=recovery-disk.img,format=raw \
 -device scsi-hd,drive=disk,bus=scsi0.0 -device virtio-rng-device \
 > guest.log 2>&1 || { tail -100 guest.log; exit 1; }
tail -55 guest.log
for id in 20022 40022 30022; do
 grep -E "Board matched: .*[(]0x$id[)]" guest.log
done
grep -F 'PASS released kernel bytes on boot_b' guest.log
grep -F 'PASS OrangeFox API 3 install and restore on virtual GPT' guest.log
if grep -E 'Oops:|Kernel panic|FAIL |STOP -' guest.log; then exit 1; fi
test "$before" = "$(part_hash)"
echo 'PASS GPT and all six boot-related partitions unchanged after restore'
grep -E '^PASS (released kernel|OrangeFox)' guest.log >> "$dest/build.txt"
echo 'PASS virtual GPT and all six boot-related partitions unchanged after restore' >> "$dest/build.txt"
if [[ -n ${GITHUB_SHA:-} ]]; then echo "OrangeFox packaging commit $GITHUB_SHA" >> "$dest/build.txt"; fi
cd "$dest"
sha256sum Image.gz "${boards[@]}" kernel.config spes-linux-source.tar.gz README.md build.txt OrangeFox.md *.zip > SHA256SUMS
sha256sum -c --strict SHA256SUMS
cat SHA256SUMS
