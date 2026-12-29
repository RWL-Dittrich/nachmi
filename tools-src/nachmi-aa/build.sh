#!/bin/sh
# Cross-builds nachmi-aa for the unit into build/nachmi-aa. Needs openauto/cross built first (its README).
set -e
D=$(cd "$(dirname "$0")" && pwd -P)  # real path: CMakeLists finds aasdk/ and libimxvpuapi/ via ../../
sh "$(cd "$(dirname "$0")" && pwd)/../../scripts/fetch-open-sysroot.sh" >/dev/null  # toolchain.cmake links against it
cmake -S "$D" -B "$D/build-cmake" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$D/../../openauto/cross/toolchain.cmake" \
    -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build "$D/build-cmake" -j"$(nproc)"
mkdir -p "$D/build"
arm-linux-gnueabihf-strip -o "$D/build/nachmi-aa" "$D/build-cmake/nachmi-aa"
# Fail if anything needs a newer glibc than the unit's 2.18.
readelf -VW "$D/build/nachmi-aa" | grep -oE 'GLIBC_[0-9.]+' | sort -uV | tail -1 \
  | awk -F_ '{split($2,v,"."); if (v[1]>2 || v[2]>18) {print "needs " $0; exit 1}}'
ls -la "$D/build/nachmi-aa"
