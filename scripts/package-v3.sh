set -euo pipefail
root=$(realpath "$(dirname "$0")/..")
# The diagnostic profile keeps its images. android-check uses a temporary directory.
if [[ $# == 0 ]]; then
 : > empty.cpio
 set -- probe verify probe/initramfs.cpio.gz empty.cpio
elif [[ $# != 4 ]]; then
 echo "Expected output directory, unpack directory, generic and vendor ramdisks" >&2
 exit 2
fi
out=$1
check=$2
generic=$3
vendor=$4
kernel=arch/arm64/boot/Image.gz
dtb=arch/arm64/boot/dts/qcom/sm6225-xiaomi-spes-sm5602.dtb
mkdir -p "$out" "$check"
boot_img="$out/boot-spes-probe.img"
vendor_img="$out/vendor_boot-spes-probe.img"
mkbootimg --header_version 3 --pagesize 4096 --base 0 --kernel_offset 0x8000 \
 --ramdisk_offset 0x2000000 --tags_offset 0x1e00000 --dtb_offset 0x1f00000 \
 --kernel "$kernel" --dtb "$dtb" --ramdisk "$generic" --vendor_ramdisk "$vendor" \
 --vendor_boot "$vendor_img" --board spes --output "$boot_img"
python3 "$root/tests/boot_layout.py" --exact "$boot_img" "$vendor_img" | tee probe/layout.txt
unpack_bootimg --boot_img "$vendor_img" --out "$check/vendor" > "$out/vendor-header.txt"
unpack_bootimg --boot_img "$boot_img" --out "$check/v3" > "$out/boot-header.txt"
cmp "$check/v3/kernel" "$kernel"
cmp "$check/v3/ramdisk" "$generic"
cmp "$check/vendor/dtb" "$dtb"
if [[ -s "$vendor" ]]; then
 cmp "$check/vendor/vendor_ramdisk" "$vendor"
fi
