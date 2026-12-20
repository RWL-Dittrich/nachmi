#!/bin/sh
# Builds the open sysroot the unit's HMI is built against, from Ubuntu 16.04 packages only (scripts/open-sysroot.txt,
# SHA-256 pinned): no file from the unit's firmware, so it also builds on CI. Into $NACHMI_OPEN (default
# ~/nachmi/work/open-sysroot), the packages cached in $NACHMI_OPEN/dl:
#   sysroot/lib       glibc 2.23 and libgcc_s, real (their symbol versions must be right; build.sh fails on anything
#                     newer than the unit's glibc 2.18 / libstdc++ 6.0.19), zlib (only for aasdk's CMake)
#   sysroot/usr/lib   crt*.o, libc.so (linker script), libm/libcrypt/libutil.so links, libstdc++.so.6, and link stubs
#                     (tools-src/linkstub) of Qt 5.5.1 Core, Gui, Qml, Quick, DBus, Sql, libwayland-client, libdbus-1,
#                     libEGL (with wayland-egl's functions, as the unit's Vivante one), libGLESv2, libasound and libvpu
#                     (libvpu.names: no open package has it): the names the unit's libraries export, no code
#   include           the Qt 5.5.1 headers, with our QtCore/qconfig.h (newhmi/qconfig.h: the vendor build's)
#   bin/moc           Qt 5.5.1 moc for the laptop (amd64)
# Runs on every build script that needs it: it rebuilds only when open-sysroot.txt, mkstub.py, libvpu.names or
# qconfig.h is newer.
# Needs curl, dpkg-deb, python3, arm-linux-gnueabihf-gcc.
set -e
R=$(cd "$(dirname "$0")/.." && pwd)
O=${NACHMI_OPEN:-$HOME/nachmi/work/open-sysroot}
L=$R/scripts/open-sysroot.txt
if [ -f "$O/.done" ] && [ "$O/.done" -nt "$L" ] && [ "$O/.done" -nt "$R/tools-src/linkstub/mkstub.py" ] \
    && [ "$O/.done" -nt "$R/tools-src/linkstub/libvpu.names" ] \
    && [ "$O/.done" -nt "$R/newhmi/qconfig.h" ]; then
    echo "open sysroot up to date: $O"; exit 0
fi
mkdir -p "$O/dl"
rm -rf "$O/x" "$O/sysroot" "$O/include" "$O/bin" "$O/.done"
grep -v '^#' "$L" | while read -r arch path sum; do
    [ -n "$arch" ] || continue
    f=$O/dl/$(basename "$path")
    if ! echo "$sum  $f" | sha256sum -c --quiet - >/dev/null 2>&1; then
        # the release pocket moves to old-releases when Ubuntu ends xenial; the files stay the same
        case $arch in armhf) hosts="ports.ubuntu.com/ubuntu-ports old-releases.ubuntu.com/ubuntu" ;;
                      *) hosts="archive.ubuntu.com/ubuntu old-releases.ubuntu.com/ubuntu" ;; esac
        for h in $hosts; do curl -fsSL -o "$f" "http://$h/$path" && break; done
        echo "$sum  $f" | sha256sum -c --quiet - || { echo "fetch-open-sysroot: $path: wrong checksum"; rm -f "$f"; exit 1; }
    fi
    mkdir -p "$O/x/$arch"
    dpkg-deb -x "$f" "$O/x/$arch"
done
A=$O/x/armhf
mkdir -p "$O/sysroot/lib" "$O/sysroot/usr/lib" "$O/bin"
cp -P "$A"/lib/arm-linux-gnueabihf/*.so* "$O/sysroot/lib/"
rm "$O"/sysroot/lib/libdbus-1.so*  # its stub (usr/lib) is what links: the real one is versioned, the unit's not
cp "$A"/usr/lib/arm-linux-gnueabihf/crt1.o "$A"/usr/lib/arm-linux-gnueabihf/crti.o "$A"/usr/lib/arm-linux-gnueabihf/crtn.o \
   "$O/sysroot/usr/lib/"
cp -P "$A"/usr/lib/arm-linux-gnueabihf/libstdc++.so.6* "$O/sysroot/usr/lib/"
for l in Core Gui Qml Quick DBus Sql; do
    python3 "$R/tools-src/linkstub/mkstub.py" "$A/usr/lib/arm-linux-gnueabihf/libQt5$l.so.5.5.1" "libQt5$l.so.5" \
        "$O/sysroot/usr/lib/libQt5$l.so.5"
done
U=$A/usr/lib/arm-linux-gnueabihf
stub() { python3 "$R/tools-src/linkstub/mkstub.py" "$1" "$2" "$O/sysroot/usr/lib/$2"; }
stub "$U/libwayland-client.so.0.3.0" libwayland-client.so.0
stub "$A/lib/arm-linux-gnueabihf/libdbus-1.so.3.14.6" libdbus-1.so.3
stub "$U/mesa-egl/libEGL.so.1.0.0,$U/libwayland-egl.so.1.0.0" libEGL.so.1
stub "$U/mesa-egl/libGLESv2.so.2.0.0" libGLESv2.so.2
stub "$U/libasound.so.2.0.0" libasound.so.2
stub "$R/tools-src/linkstub/libvpu.names" libvpu.so.4
# what the firmware sysroot had besides the libraries: link names for -lm -lcrypt -lutil, a libc.so script
for l in m.so.6 crypt.so.1 util.so.1; do ln -s "../../lib/lib$l" "$O/sysroot/usr/lib/lib${l%.*}"; done
printf 'OUTPUT_FORMAT(elf32-littlearm)\nGROUP ( /lib/libc.so.6 AS_NEEDED ( /lib/ld-linux-armhf.so.3 ) )\n' \
    >"$O/sysroot/usr/lib/libc.so"
cp -r "$A/usr/include/arm-linux-gnueabihf/qt5" "$O/include"
cp "$R/newhmi/qconfig.h" "$O/include/QtCore/qconfig.h"
cp "$O/x/amd64/usr/lib/x86_64-linux-gnu/qt5/bin/moc" "$O/bin/moc"
rm -rf "$O/x"
touch "$O/.done"
echo "open sysroot in $O"
