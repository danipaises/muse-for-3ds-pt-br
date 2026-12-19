#!/usr/bin/env bash
# Package a previously built devkitARM executable on a supported host.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
app=PaisesMuseCharm3DS
output="$(pwd)/dist"
temp="$(mktemp -d)"
trap 'rm -rf "$temp"' EXIT

for ext in 3dsx smdh elf; do
    test -s "$app.$ext" || { echo "Missing $app.$ext. Run bash build.sh first." >&2; exit 1; }
done

bash tools/get-cia-tools.sh
suffix=
if [[ "$(uname -s)" != Linux ]]; then suffix=.exe; fi
tools/bin/bannertool"$suffix" makebanner -i resources/banner.png -a resources/banner.wav -o "$temp/banner.bnr"
tools/bin/makerom"$suffix" -f cia -target t -elf "$app.elf" -rsf app.rsf \
    -icon "$app.smdh" -banner "$temp/banner.bnr" -o "$temp/$app.cia"
test -s "$temp/$app.cia"

mkdir -p "$temp/package/3ds/$app" "$temp/package/tools" "$temp/package/docs" "$temp/package/third_party" "$output"
cp "$app.3dsx" "$app.smdh" "$temp/package/3ds/$app/"
cp "$temp/$app.cia" LICENSE THIRD_PARTY.md SIGN-IN.md "$temp/package/"
cp docs/INSTALACAO.md "$temp/package/docs/"
cp tools/companion.{py,html} "$temp/package/tools/"
cp -R third_party/jsqr "$temp/package/third_party/"
(
    cd "$temp/package"
    zip -X -qr "$temp/$app.zip" .
)
cp "$temp/$app.cia" "$app.3dsx" "$app.smdh" "$temp/$app.zip" "$output/"
(
    cd "$output"
    sha256sum "$app.cia" "$app.3dsx" "$app.smdh" "$app.zip" > SHA256SUMS
)
