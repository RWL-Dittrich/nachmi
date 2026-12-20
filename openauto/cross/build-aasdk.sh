#!/bin/sh
# Cross-builds aasdk (aasdk/ at the top of the repo: our fork of opencardev/aasdk, a submodule; its NACHMI.md) for the unit into
# cross/build-aasdk, static, against the dependencies from build-deps.sh. Our changes: static Boost / static
# libraries, sensor 23 (the EV energy model), and Cryptor refusing a message after the session ended (it was
# SSL_write(nullptr), a segfault, car 2026-11-10).
set -e
C=$(cd "$(dirname "$0")" && pwd)
A=$C/../../aasdk
P=$C/prefix
B=$C/build-aasdk
sh "$(cd "$(dirname "$0")" && pwd)/../../scripts/fetch-open-sysroot.sh" >/dev/null  # toolchain.cmake links against it
cmake -S "$A" -B "$B" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$C/toolchain.cmake" -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
    -DAASDK_STATIC=ON -DSKIP_BUILD_PROTOBUF=ON -DSKIP_BUILD_ABSL=ON -DAASDK_TEST=OFF \
    -DProtobuf_INCLUDE_DIR="$P/include" -DProtobuf_LIBRARY="$P/lib/libprotobuf.a" \
    -DPROTOBUF_PROTOC_EXECUTABLE=/usr/bin/protoc -DProtobuf_PROTOC_EXECUTABLE=/usr/bin/protoc \
    -DBOOST_ROOT="$P" -DBoost_NO_SYSTEM_PATHS=ON -DOPENSSL_ROOT_DIR="$P" -DOPENSSL_USE_STATIC_LIBS=ON \
    -DLIBUSB_1_INCLUDE_DIR="$P/include/libusb-1.0" -DLIBUSB_1_LIBRARY="$P/lib/libusb-1.0.a" \
    -DZLIB_LIBRARY="${NACHMI_OPEN:-$HOME/nachmi/work/open-sysroot}/sysroot/lib/libz.so.1"  # CMake 4's FindOpenSSL asks for zlib when static; nothing of ours links it
cmake --build "$B" -j"$(nproc)"
ls -la "$B"/lib/*.a
