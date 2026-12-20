#!/bin/sh
# Cross-builds qmlrun for the unit: host arm-linux-gnueabihf-g++, Qt 5.5.1 headers,
# linked against the firmware's own glibc 2.18 / libstdc++ 6.0.19 / Qt 5.5.0.
# Needs work/qt55-src/{include,sysroot} (see notes/qmlrun-build.md).
set -e
. ~/nachmi/env.sh >/dev/null 2>&1
Q=~/nachmi/work/qt55-src
S=$Q/sysroot
OUT=${1:-~/nachmi/work/qmlrun}
arm-linux-gnueabihf-g++ -std=c++11 -O2 -fPIC -fno-stack-protector -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard \
    -I"$Q/include" -I"$Q/include/QtCore" -I"$Q/include/QtGui" -I"$Q/include/QtQml" \
    "$(dirname "$0")/main.cpp" -o "$OUT" \
    --sysroot="$S" -nodefaultlibs \
    -L"$S/lib" -L"$S/usr/lib" -Wl,-rpath-link,"$S/lib:$S/usr/lib" \
    -Wl,--dynamic-linker=/lib/ld-linux-armhf.so.3 \
    -l:libQt5Qml.so.5 -l:libQt5Gui.so.5 -l:libQt5Core.so.5 -l:libwayland-client.so.0 \
    -l:libstdc++.so.6 -l:libm.so.6 -l:libgcc_s.so.1 -l:libc.so.6
# Fail if anything needs a newer glibc/libstdc++ than the unit has.
readelf -VW "$OUT" | grep -oE '(GLIBC|GLIBCXX|CXXABI)_[0-9.]+' | sort -u | tee /dev/stderr \
  | awk -F_ '{split($2,v,"."); if (($1=="GLIBC" && (v[1]>2 || v[2]>18)) || ($1=="GLIBCXX" && v[3]>19) || ($1=="CXXABI" && v[3]>7)) bad=1} END{exit bad}'
echo "built $OUT"
