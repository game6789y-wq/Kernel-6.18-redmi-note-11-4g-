set -eu
base=https://raw.githubusercontent.com/GuidixX/kernel_xiaomi_sm6225-mainline/b19df8dc65fe015a18b626b634d0750d66b41c33
d=arch/arm64/boot/dts/qcom
for file in "$d"/sm6225.dtsi "$d"/sm6225-xiaomi-spes-sm5602.dts include/dt-bindings/clock/qcom,{gcc-sm6225,dispcc-sm6225,sm6225-gpucc}.h; do
 curl -fsSL --retry 3 "$base/$file" -o "$file" &
done
wait
sha256sum -c "$(dirname "$0")/board.sha256"
make qcom/sm6225-xiaomi-spes-sm5602.dtb
