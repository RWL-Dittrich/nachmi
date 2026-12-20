#!/bin/sh
# Laptop build of nachmi-hmi (car emulator, car-emulator.md), without the vendor wl_ivi registration.
# -> build-host/nachmi-hmi + build-host/qml/
# Uses Qt 5.5.1 built for the laptop in work/qt55-host (notes/qt55-host-build.md), the same Qt as the car (5.5.0),
# so QML that the car rejects fails here too. QT=system builds against Ubuntu's Qt 5.15 instead.
set -e
D=$(cd "$(dirname "$0")" && pwd)
Q=~/nachmi/work/qt55-host
mkdir -p "$D/build-host"
if [ "${QT:-qt55}" = system ]; then
    FLAGS=$(pkg-config --cflags --libs Qt5Quick Qt5Qml Qt5DBus Qt5Gui Qt5Sql)
    MOC=$(pkg-config --variable=host_bins Qt5Core)/moc
else
    [ -x "$Q/bin/qmake" ] || { echo "no laptop Qt 5.5 in $Q (notes/qt55-host-build.md), or use QT=system"; exit 1; }
    FLAGS="$(PKG_CONFIG_PATH=$Q/lib/pkgconfig pkg-config --cflags --libs Qt5Quick Qt5Qml Qt5DBus Qt5Gui Qt5Sql) -Wl,-rpath,$Q/lib"
    MOC=$Q/bin/moc
fi
# objs.mk: moc for every header with Q_OBJECT, each file compiled on its own in parallel and only when changed, then
# the link. Objects in obj-host/ (obj-host-system/ for QT=system: other headers).
rm -rf "$D/build-host/moc"  # the moc files of the one-run build (before 2026-11-13)
make -s -C "$D" -f objs.mk -j16 OBJ=obj-host$([ "${QT:-qt55}" = system ] && echo -system) BIN="$D/build-host/nachmi-hmi" \
    DEPS="build-host.sh objs.mk" CXX=g++ MOC="$MOC" MOCFLAGS=-DNACHMI_NO_IVI \
    CXXFLAGS="-std=c++11 -O2 -fPIC -DNACHMI_NO_IVI $FLAGS" LDFLAGS="$FLAGS"
rm -rf "$D/build-host/qml"
cp -r "$D/qml" "$D/build-host/qml"
# developer settings (src/dev): the script, and the SSH server when tools-src/dropbear has been built
cp "$D/scripts/devnet.sh" "$D/build-host/devnet.sh"
cp "$D/../bootstart/nachmi-logs.cmd" "$D/build-host/savelogs.sh"  # About, "Save logs to USB" (src/settings/LogDump)
[ -x "$D/../tools-src/sigsweep/build/sigsweep-host" ] && cp "$D/../tools-src/sigsweep/build/sigsweep-host" "$D/build-host/sigsweep"
echo "built $D/build-host/nachmi-hmi (+ build-host/qml) with Qt ${QT:-5.5 from work/qt55-host}"
