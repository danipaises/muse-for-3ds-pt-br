#!/usr/bin/env bash
# Fetch makerom and bannertool into tools/bin.
#
# devkitPro's pacman repo does not carry either of these, and without them
# there is no .cia -- only the .3dsx. Both are single self-contained .exe
# builds, so this is just download + extract. Idempotent: safe to re-run.
#
#   bash tools/get-cia-tools.sh
#
# Supports Linux x86-64 and Git Bash / devkitPro MSYS2 on Windows.

set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")"
BIN="$(pwd)/bin"
mkdir -p "$BIN"

MAKEROM_URL="https://github.com/3DSGuy/Project_CTR/releases/download/makerom-v0.19.0/makerom-v0.19.0-win_x86_64.zip"
BANNERTOOL_URL="https://github.com/carstene1ns/3ds-bannertool/releases/download/1.2.3/bannertool-1.2.3-windows.zip"

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

# devkitPro's MSYS2 shell ships without unzip, so fall back to Python's zipfile
# or Windows PowerShell when unzip is missing.
extract_zip() {
    local zip="$1" dest="$2"
    if command -v unzip >/dev/null 2>&1; then
        unzip -oq "$zip" -d "$dest"
    elif command -v python >/dev/null 2>&1; then
        python -c "import sys, zipfile; zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])" "$zip" "$dest"
    elif [ -x /c/Windows/System32/WindowsPowerShell/v1.0/powershell.exe ]; then
        /c/Windows/System32/WindowsPowerShell/v1.0/powershell.exe -NoProfile -Command \
            "Expand-Archive -LiteralPath '$(cygpath -w "$zip")' -DestinationPath '$(cygpath -w "$dest")' -Force"
    else
        echo "  error: no unzip, python or powershell found to extract $zip" >&2
        return 1
    fi
}

fetch_makerom() {
    if [ -x "$BIN/makerom.exe" ]; then
        echo "  makerom    already present"
        return
    fi
    echo "  makerom    downloading..."
    curl -fLsS --max-time 180 -o "$TMP/mk.zip" "$MAKEROM_URL"
    echo "88df4455e60556374e202d507f54ee03fac7493ec9554ab853157524b6d69db0  $TMP/mk.zip" | sha256sum -c -
    extract_zip "$TMP/mk.zip" "$TMP/mk"
    cp "$TMP/mk/makerom.exe" "$BIN/"
}

fetch_bannertool() {
    if [ -x "$BIN/bannertool.exe" ]; then
        echo "  bannertool already present"
        return
    fi
    echo "  bannertool downloading..."
    curl -fLsS --max-time 180 -o "$TMP/bt.zip" "$BANNERTOOL_URL"
    echo "d0f277bd875e2ad411844378155d27afe124780fcccbd81d9a594e886e2dd3c4  $TMP/bt.zip" | sha256sum -c -
    extract_zip "$TMP/bt.zip" "$TMP/bt"
    # The zip nests the exe one directory deep, so find it rather than
    # hard-coding the release's folder name.
    cp "$(find "$TMP/bt" -name bannertool.exe -type f | head -1)" "$BIN/"
}

fetch_linux() {
    local name="$1" url="$2" checksum="$3" archive="$4"
    if [ -x "$BIN/$name" ]; then return; fi
    local dest="$TMP/$name"
    mkdir -p "$dest"
    curl -fLsS --max-time 180 "$url" -o "$TMP/$archive"
    echo "$checksum  $TMP/$archive" | sha256sum -c -
    case "$archive" in
        *.zip) extract_zip "$TMP/$archive" "$dest" ;;
        *.tar.gz) tar -xzf "$TMP/$archive" -C "$dest" ;;
    esac
    local executable
    executable="$(find "$dest" -name "$name" -type f -print -quit)"
    install -m 755 "$executable" "$BIN/$name"
}

case "$(uname -s)" in
    Linux)
        if [ "$(uname -m)" != x86_64 ]; then
            echo "Linux x86_64 is required for prebuilt CIA tools." >&2
            exit 1
        fi
        fetch_linux makerom \
            https://github.com/3DSGuy/Project_CTR/releases/download/makerom-v0.19.0/makerom-v0.19.0-ubuntu_x86_64.zip \
            287b809dec064e0ad597e3d272c49ecb7eed41693d5ee6fef9d8a8aa24c2497e makerom.zip
        fetch_linux bannertool \
            https://github.com/carstene1ns/3ds-bannertool/releases/download/1.2.3/bannertool-1.2.3-linux.tar.gz \
            748519d200519db18e9fd00c332ac32f5411e41230258291e89953a76c1f7155 bannertool.tar.gz
        ;;
    MINGW*|MSYS*|CYGWIN*) fetch_makerom; fetch_bannertool ;;
    *) echo "Unsupported CIA tools platform: $(uname -s)" >&2; exit 1 ;;
esac

echo "CIA tools ready in $BIN"
