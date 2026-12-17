#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
export ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-
curl --retry 3 -fsSLo linux.tar.xz https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-6.18.tar.xz
echo '9106a4605da9e31ff17659d958782b815f9591ab308d03b0ee21aad6c7dced4b  linux.tar.xz' | sha256sum -c -
tar xf linux.tar.xz
cd linux-6.18
export PROFILE=${PROFILE:-diagnostic-only}
case "$PROFILE" in
 diagnostic-only|io-check|graphics-check|android-check) ;;
 *) echo "Unknown profile: $PROFILE" >&2; exit 1 ;;
esac
test ! -e probe || { echo "Use a clean build directory" >&2; exit 1; }
bash ../board.sh
if [[ $PROFILE == io-check || $PROFILE == android-check ]]; then
 patch -p1 --batch --forward < ../ufs.patch
fi
bash ../configure.sh
make qcom/sm6225-xiaomi-spes-sm5602.dtb
make -j"$(nproc)" Image.gz
if [[ $PROFILE == io-check ]]; then
 bash ../io-check.sh
elif [[ $PROFILE == graphics-check ]]; then
 bash ../graphics-check.sh
elif [[ $PROFILE == android-check ]]; then
 bash ../android-check.sh
else
 bash ../package.sh
fi
