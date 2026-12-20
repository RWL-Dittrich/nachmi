#!/bin/sh
# Cross-builds nachmi-hmi for the unit into build/: host arm-linux-gnueabihf-g++, Qt 5.5.1 headers, linked against
# the open sysroot (scripts/fetch-open-sysroot.sh, fetched here on the first build): Ubuntu's glibc and libstdc++
# and link stubs of Qt 5.5.1, no file from the firmware. On the unit it runs with the firmware's glibc 2.18,
# libstdc++ 6.0.19 and Qt 5.5.0 (the check below; scripts/check-firmware-symbols.sh compares every symbol).
set -e
if [ -f ~/nachmi/env.sh ]; then . ~/nachmi/env.sh >/dev/null 2>&1; fi  # the workspace (none on CI)
D=$(cd "$(dirname "$0")" && pwd)
sh "$D/../scripts/fetch-open-sysroot.sh" >/dev/null
O=${NACHMI_OPEN:-$HOME/nachmi/work/open-sysroot}
Q=$O/include
S=$O/sysroot
# qt-private/: the one Qt platform header IviShell uses (Qt 5.5.1 source; Ubuntu ships it in a private-dev package)
# the same Qt 5.5.1 moc: the laptop Qt build's when there is one, else Ubuntu's from the open sysroot
MOC=$HOME/nachmi/work/qt55-host/bin/moc; [ -x "$MOC" ] || MOC=$O/bin/moc
OUT=$D/build/nachmi-hmi
mkdir -p "$D/build"
# objs.mk: moc for every header with Q_OBJECT (Qt 5.5.1's moc, laptop build, writes the same format the unit's Qt
# 5.5.0 reads), each file compiled on its own in parallel and only when changed, then the link. Objects in obj-arm/,
# outside build/, which is copied to the stick as it is.
make -s -C "$D" -f objs.mk -j16 OBJ=obj-arm BIN="$OUT" DEPS="build.sh objs.mk $O/.done" \
    CXX=arm-linux-gnueabihf-g++ MOC="$MOC" MOCFLAGS= \
    CXXFLAGS="-std=c++11 -O2 -fPIC -fno-stack-protector -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard \
    -I$D/qt-private -I$Q -I$Q/QtCore -I$Q/QtGui -I$Q/QtQml -I$Q/QtDBus --sysroot=$S" \
    LDFLAGS="--sysroot=$S -nodefaultlibs \
    -L$S/lib -L$S/usr/lib -Wl,-rpath-link,$S/lib:$S/usr/lib \
    -Wl,--dynamic-linker=/lib/ld-linux-armhf.so.3 \
    -l:libQt5Quick.so.5 -l:libQt5Qml.so.5 -l:libQt5Gui.so.5 -l:libQt5DBus.so.5 -l:libQt5Sql.so.5 -l:libQt5Core.so.5 -l:libwayland-client.so.0 \
    -l:libstdc++.so.6 -l:libm.so.6 -l:libgcc_s.so.1 -l:libc.so.6"
rm -rf "$D/build-moc"  # the moc files of the one-run build (before 2026-11-13)
# Fail if anything needs a newer glibc/libstdc++ than the unit has.
readelf -VW "$OUT" | grep -oE '(GLIBC|GLIBCXX|CXXABI)_[0-9.]+' | sort -u | tee /dev/stderr \
  | awk -F_ '{split($2,v,"."); if (($1=="GLIBC" && (v[1]>2 || v[2]>18)) || ($1=="GLIBCXX" && v[3]>19) || ($1=="CXXABI" && v[3]>7)) bad=1} END{exit bad}'
rm -rf "$D/build/qml"
cp -r "$D/qml" "$D/build/qml"
# developer settings (src/dev): the script, and the SSH server when tools-src/dropbear has been built
cp "$D/scripts/devnet.sh" "$D/build/devnet.sh"
cp "$D/../bootstart/nachmi-logs.cmd" "$D/build/savelogs.sh"  # About, "Save logs to USB" (src/settings/LogDump)
[ -x "$D/../tools-src/dropbear/build/dropbear" ] && cp "$D/../tools-src/dropbear/build/dropbear" "$D/build/dropbear"
[ -x "$D/../tools-src/sftp-server/build/sftp-server" ] && cp "$D/../tools-src/sftp-server/build/sftp-server" "$D/build/sftp-server"
# the bus logger: bootstart/run.sh logs the CarPlay daemon's messages with it (cp-bus.log in the run folder)
[ -x "$D/../tools-src/dbuslog/build/dbuslog" ] && cp "$D/../tools-src/dbuslog/build/dbuslog" "$D/build/dbuslog"
# the signal sweep, started from the Drive logs page (src/settings/LogDump)
[ -x "$D/../tools-src/sigsweep/build/sigsweep" ] && cp "$D/../tools-src/sigsweep/build/sigsweep" "$D/build/sigsweep"
echo "built $OUT (+ build/qml)"
