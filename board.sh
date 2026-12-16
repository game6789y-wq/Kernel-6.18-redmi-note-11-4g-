set -euo pipefail
base=https://raw.githubusercontent.com/GuidixX/kernel_xiaomi_sm6225-mainline/b19df8dc65fe015a18b626b634d0750d66b41c33
src=$(realpath "$(dirname "$0")")
while read -r digest file; do
 curl -fsSL --retry 3 "$base/$file" -o "$file"
done < "$src/board.sha256"
sha256sum -c "$src/board.sha256"
patch -p1 --batch --forward < "$src/sm6225.patch"
