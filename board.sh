set -euo pipefail
base=https://raw.githubusercontent.com/GuidixX/kernel_xiaomi_sm6225-mainline/b19df8dc65fe015a18b626b634d0750d66b41c33
src=$(realpath "$(dirname "$0")")
fetch_sources() {
while read -r digest file; do
 curl -fsSL --retry 3 "$base/$file" -o "$file"
done < "$src/$1.sha256"
sha256sum -c "$src/$1.sha256"
}
fetch_sources board
patch -p1 --batch --forward < "$src/sm6225.patch"
if [[ $PROFILE == graphics-check || $PROFILE == android-check ]]; then
 fetch_sources graphics
 patch -p1 --batch --forward < "$src/graphics.patch"
fi
if [[ $PROFILE == android-check ]]; then
 patch -p1 --batch --forward < "$src/wireless.patch"
 touchdir=drivers/input/touchscreen
 cp "$src"/spes-fts.{c,h} "$touchdir/"
 printf '\nobj-$(CONFIG_TOUCHSCREEN_SPES_FTS) += spes-fts.o\n' >> "$touchdir/Makefile"
 cat >> "$touchdir/Kconfig" <<'KCONFIG'

config TOUCHSCREEN_SPES_FTS
 bool "Xiaomi spes FT3418 input-only diagnostic"
 depends on INPUT_TOUCHSCREEN && I2C && GPIOLIB && OF && PINCTRL
KCONFIG
 gcc -Wall -Werror "$src/test-fts.c" -o test-fts
 ./test-fts
fi
