#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
root=$PWD
export ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-
export PROFILE=${PROFILE:-diagnostic-only}
case "$PROFILE" in
 diagnostic-only|io-check|graphics-check|android-check) ;;
 *) echo "Unknown profile: $PROFILE" >&2; exit 1 ;;
esac
if [[ -e linux-6.18/probe ]]; then
 echo "Existing output in linux-6.18/probe/. Start from a clean checkout." >&2
 exit 1
fi

curl --retry 3 -fsSLo linux.tar.xz https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-6.18.tar.xz
echo '9106a4605da9e31ff17659d958782b815f9591ab308d03b0ee21aad6c7dced4b  linux.tar.xz' | sha256sum -c -
tar xf linux.tar.xz
cd linux-6.18
bash "$root/scripts/board.sh"
bash "$root/scripts/configure.sh"
make qcom/sm6225-xiaomi-spes-sm5602.dtb
make -j"$(nproc)" Image.gz

if [[ $PROFILE == diagnostic-only ]]; then
 bash "$root/scripts/package.sh"
else
 bash "$root/tests/$PROFILE.sh"
fi
