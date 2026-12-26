set -euo pipefail
board_repo=GuidixX/kernel_xiaomi_sm6225-mainline
board_ref=b19df8dc65fe015a18b626b634d0750d66b41c33
base=https://raw.githubusercontent.com/$board_repo/$board_ref
root=$(realpath "$(dirname "$0")/..")
fetch_sources() {
 local digest file
 while read -r digest file; do
  # A temporary CDN failure must never change the source revision or checksum.
  if ! curl -fsSL --retry 3 "$base/$file" -o "$file"; then
   echo "Retrying pinned $file through GitHub Contents" >&2
   curl -fsSL --retry 4 -H 'Accept: application/vnd.github.raw+json' \
    "https://api.github.com/repos/$board_repo/contents/$file?ref=$board_ref" -o "$file"
  fi
 done < "$root/board/$1.sha256"
 sha256sum -c "$root/board/$1.sha256"
}
# Android 17 common kernel. Keep the three device mapper targets, fscrypt,
# F2FS, and bio handling from one revision. Check both sides of the import.
if [[ $PROFILE == kernel || $PROFILE == android-check ]]; then
 sha256sum -c "$root/board/linux-storage.sha256"
 (
  board_repo=aosp-mirror/kernel_common
  board_ref=1afe39edbe66c201d26f23f2e3396583238f6842
  base=https://raw.githubusercontent.com/$board_repo/$board_ref
  fetch_sources android-storage
 )
fi
fetch_sources board
patch -p1 --batch --forward < "$root/board/patches/sm6225.patch"
if [[ $PROFILE == graphics-check || $PROFILE == android-check || $PROFILE == kernel ]]; then
 fetch_sources graphics
 patch -p1 --batch --forward < "$root/board/patches/graphics.patch"
fi
if [[ $PROFILE == android-check || $PROFILE == kernel ]]; then
 patch -p1 --batch --forward < "$root/board/patches/wireless.patch"
 patch -p1 --batch --forward < "$root/board/patches/audio.patch"
 patch -p1 --batch --forward < "$root/board/patches/phone.patch"
 patch -p1 --batch --forward < "$root/board/patches/sm6225-services.patch"
 fetch_sources camera
 cp "$root/board/camera/camss-sm6225.h" drivers/media/platform/qcom/camss/
 cp "$root/board/camera/wl2866d.c" drivers/regulator/
 cp "$root/board/camera/sm6225-xiaomi-spes-camera.dts" arch/arm64/boot/dts/qcom/
 patch -p1 --batch --forward < "$root/board/patches/camera.patch"
 touchdir=drivers/input/touchscreen
 cp "$root/board/touchscreen"/spes-fts.{c,h} "$touchdir/"
 printf '\nobj-$(CONFIG_TOUCHSCREEN_SPES_FTS) += spes-fts.o\n' >> "$touchdir/Makefile"
 cat >> "$touchdir/Kconfig" <<'KCONFIG'

config TOUCHSCREEN_SPES_FTS
 bool "Xiaomi spes FT3418 input-only diagnostic"
 depends on INPUT_TOUCHSCREEN && I2C && GPIOLIB && OF && PINCTRL
KCONFIG
 gcc -Wall -Werror -I"$root/board/touchscreen" "$root/tests/test-fts.c" -o test-fts
 ./test-fts
fi
if [[ $PROFILE == io-check || $PROFILE == android-check || $PROFILE == kernel ]]; then
 patch -p1 --batch --forward < "$root/board/patches/ufs.patch"
fi
if [[ $PROFILE == kernel ]]; then
 # Keep the bootloader's original DTB/DTBO combination on disk. Only this
 # build embeds all supported trees. The early selector runs before probing.
 cp "$root/board/boot/"sm6225-xiaomi-*.dts arch/arm64/boot/dts/qcom/
 cp "$root/board/boot/"{spes-board.dts,spes-max.dts,spes-nfc.dts,spes-fdt.h,spes-setup.h} arch/arm64/kernel/
 printf '\nobj-y += spes-board.dtb.o spes-max.dtb.o spes-nfc.dtb.o\n' >> arch/arm64/kernel/Makefile
 patch -p1 --batch --forward < "$root/board/patches/boot-handoff.patch"
fi
