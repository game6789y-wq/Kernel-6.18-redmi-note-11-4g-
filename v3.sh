set -eu
: > empty.cpio
mkbootimg --header_version 3 --pagesize 4096 --base 0 --kernel_offset 0x8000 \
 --ramdisk_offset 0x2000000 --tags_offset 0x1e00000 --dtb_offset 0x1f00000 \
 --kernel probe/Image.gz --dtb probe/sm6225-xiaomi-spes-sm5602.dtb \
 --ramdisk probe/initramfs.cpio.gz --vendor_ramdisk empty.cpio \
 --vendor_boot probe/vendor_boot-spes-probe.img --board spes --output probe/boot-spes-probe.img
unpack_bootimg --boot_img probe/vendor_boot-spes-probe.img --out verify/vendor > probe/vendor-header.txt
unpack_bootimg --boot_img probe/boot-spes-probe.img --out verify/v3 > probe/boot-header.txt
cmp verify/v3/kernel probe/Image.gz
cmp verify/v3/ramdisk probe/initramfs.cpio.gz
cmp verify/vendor/dtb probe/sm6225-xiaomi-spes-sm5602.dtb
