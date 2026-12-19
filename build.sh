#!/usr/bin/env bash
# Build muse-for-3ds.
#
# The project lives at C:\developer\muse-for-3ds on purpose: devkitPro's
# Makefile cannot handle a path containing a space, and GNU make gives no way to
# fix that. Keep it space-free.
#
# Run it through devkitPro's MSYS2 shell so DEVKITPRO resolves:
#   C:\devkitPro\msys2\usr\bin\bash.exe -lc "bash /c/developer/muse-for-3ds/build.sh"
#
# Or from inside that shell:  ./build.sh

set -u
app=PaisesMuseCharm3DS

if [ -f /etc/profile.d/devkit-env.sh ]; then
  . /etc/profile.d/devkit-env.sh
fi
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export DEVKITARM=${DEVKITARM:-$DEVKITPRO/devkitARM}

cd "$(dirname "${BASH_SOURCE[0]}")" || exit 1

echo "DEVKITPRO=$DEVKITPRO"
echo "gcc: $($DEVKITARM/bin/arm-none-eabi-gcc -dumpversion 2>&1)"
echo "pwd: $(pwd)"
echo

make "$@" || exit $?
case " $* " in
  *" clean "*|*" art "*|*" tools "*) exit 0 ;;
  *" cia "*) test -s "$app.cia" || exit 1 ;;
esac
for f in "$app.3dsx" "$app.elf" "$app.smdh"; do
  test -s "$f" || { echo "missing $f" >&2; exit 1; }
done
ls -la "$app.3dsx" "$app.elf" "$app.smdh"
echo "Deploy with $DEVKITPRO/tools/bin/3dslink $(pwd)/$app.3dsx"
