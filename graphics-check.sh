#!/bin/bash
set -euo pipefail
src=$(realpath "$(dirname "$0")")
test "$(make -s kernelrelease)" = 6.18.0-spes-graphics-check
grep -qx '# CONFIG_BLOCK is not set' .config
dtb=arch/arm64/boot/dts/qcom/sm6225-xiaomi-spes-sm5602.dtb
test "$(fdtget "$dtb" / compatible)" = 'xiaomi,spes qcom,sm6225'
mkdir probe
mdss=/soc@0/display-subsystem@5e00000
dsi=$mdss/dsi@5e94000
panel=$dsi/panel@0
gpu=/soc@0/gpu@5900000
check_compat() {
 test "$(fdtget "$dtb" "$1" compatible)" = "$2"
 echo "$1 $2" | tee -a probe/nodes.txt
}
check_compat "$gpu" 'qcom,adreno-610.0 qcom,adreno'
check_compat /soc@0/clock-controller@5990000 qcom,sm6225-gpucc
check_compat /soc@0/clock-controller@5f00000 qcom,sm6225-dispcc
check_compat "$mdss" qcom,sm6225-mdss
check_compat "$mdss/display-controller@5e01000" qcom,sm6225-dpu
check_compat "$panel" samsung,s6e3fc-unknown
for node in "$gpu" "$mdss" "$dsi" "$mdss/phy@5e94400"; do
 test "$(fdtget "$dtb" "$node" status)" = okay
done
out=$dsi/ports/port@1/endpoint
input=$panel/port/endpoint
check_link() {
 local target
 target=$(fdtget "$dtb" "$3" phandle)
 test -n "$target" && test "$(fdtget "$dtb" "$1" "$2")" = "$target"
}
check_link "$out" remote-endpoint "$input"
check_link "$input" remote-endpoint "$out"
check_link "$dsi" phys "$mdss/phy@5e94400"
test "$(fdtget "$dtb" "$out" data-lanes)" = '0 1 2 3'
test "$(fdtget "$dtb" "$gpu/zap-shader" firmware-name)" = qcom/sm6225/XIAOMI/SPES/a610_zap.mdt
"${CROSS_COMPILE}nm" vmlinux > verify-symbols.txt
for sym in gpu_cc_sm6225_probe disp_cc_sm6375_probe a6xx_gpu_init dpu_sm6225_cfg xiaomi_38_0c_probe; do
 grep -E " [tTrRdD] $sym$" verify-symbols.txt | tee -a probe/symbols.txt
done
"${CROSS_COMPILE}gcc" -nostdlib -static -Wl,--build-id=none -o probe-init "$src/init.S"
usr/gen_init_cpio -t 0 "$src/initramfs.list" | gzip -n > graphics-initramfs.gz
timeout 50 qemu-system-aarch64 -M virt -cpu cortex-a53 -m 512 -nodefaults -nographic \
 -serial stdio -no-reboot -kernel arch/arm64/boot/Image -initrd graphics-initramfs.gz > probe/qemu.log 2>&1
grep -F 'SPES PROBE | Linux 6.18 | initramfs reached' probe/qemu.log
cp .config probe/kernel.config
