set -euo pipefail
root=$(realpath "$(dirname "$0")/..")
mkdir -p probe
dtb=arch/arm64/boot/dts/qcom/sm6225-xiaomi-spes-sm5602.dtb
test "$(fdtget "$dtb" / compatible)" = 'xiaomi,spes qcom,sm6225'
rpm=/remoteproc/glink-edge/rpm-requests
test "$(fdtget "$dtb" /soc@0/clock-controller@1400000 compatible)" = qcom,gcc-sm6225
test "$(fdtget "$dtb" /soc@0/pinctrl@500000 compatible)" = qcom,sm6225-tlmm
test "$(fdtget "$dtb" "$rpm/clock-controller" compatible)" = 'qcom,rpmcc-sm6115 qcom,rpmcc'
test "$(fdtget "$dtb" "$rpm/regulators-0" compatible)" = qcom,rpm-pm6125-regulators
"${CROSS_COMPILE}nm" vmlinux > verify-symbols.txt
for symbol in gcc_sm6225_probe sm6225_tlmm_probe; do
 grep -E " [tT] $symbol$" verify-symbols.txt
done
test "$(make -s kernelrelease)" = 6.18.0-spes-probe
grep -qx '# CONFIG_BLOCK is not set' .config
"${CROSS_COMPILE}gcc" -nostdlib -static -Wl,--build-id=none -o probe-init "$root/initramfs/init.S"
usr/gen_init_cpio -t 0 "$root/initramfs/initramfs.list" | gzip -n > probe/initramfs.cpio.gz
cp "$dtb" arch/arm64/boot/Image.gz probe/
cp .config probe/kernel.config
mkbootimg --header_version 2 --pagesize 4096 --base 0 --kernel_offset 0x8000 \
 --ramdisk_offset 0x2000000 --tags_offset 0x1e00000 --dtb_offset 0x1f00000 \
 --kernel probe/Image.gz --dtb "$dtb" --ramdisk probe/initramfs.cpio.gz \
 --board spes --output probe/spes-6.18-probe-v2.img
unpack_bootimg --boot_img probe/spes-6.18-probe-v2.img --out verify > probe/header.txt
cmp verify/kernel probe/Image.gz
cmp verify/dtb "$dtb"
cmp verify/ramdisk probe/initramfs.cpio.gz
gzip -dc verify/kernel > verify/Image
cmp verify/Image arch/arm64/boot/Image
python3 -B "$root/tests/test-boot-layout.py"
bash "$root/scripts/package-v3.sh"
timeout 50 qemu-system-aarch64 -M virt -cpu cortex-a53 -m 512 -nodefaults -nographic \
 -serial stdio -no-reboot -kernel verify/Image -initrd verify/ramdisk > probe/qemu.log 2>&1
grep -F 'SPES PROBE | Linux 6.18 | initramfs reached' probe/qemu.log
cp "$root/docs/diagnostic.md" probe/README.md
(cd probe && sha256sum *.img *.gz *.dtb kernel.config > SHA256SUMS)
