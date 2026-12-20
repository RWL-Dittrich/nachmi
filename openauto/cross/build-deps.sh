#!/bin/sh
# Cross-builds aasdk's dependencies for the unit as static libraries into cross/prefix (toolchain.cmake, same
# flags): OpenSSL 1.1.1, libusb 1.0 (no udev), Boost 1.83 (system, log, ...), protobuf 3.21.12 (the last without
# abseil; matches Ubuntu 24.04's protoc 3.21.12). Sources are downloaded once into cross/src and checked by SHA-256.
# Usage: sh build-deps.sh [openssl|libusb|boost|protobuf ...]   (default: all)
set -e
C=$(cd "$(dirname "$0")" && pwd)
P=$C/prefix
SRC=$C/src
J=$(nproc)
sh "$(cd "$(dirname "$0")" && pwd)/../../scripts/fetch-open-sysroot.sh" >/dev/null  # toolchain.cmake links against it
mkdir -p "$SRC" "$P/lib"
export PATH="$PATH"
FLAGS="-O2 -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard -U_TIME_BITS -U_FILE_OFFSET_BITS -fno-stack-protector -fPIC"

arm-linux-gnueabihf-gcc $FLAGS -Wall -c "$C/glibc-compat.c" -o "$P/lib/glibc-compat.o"

fetch() {  # url sha256 -> unpacked dir name on stdout
    f=$SRC/$(basename "$1")
    [ -f "$f" ] || curl -fsSL "$1" -o "$f"
    echo "$2  $f" | sha256sum -c --quiet || { echo "checksum mismatch: $f" >&2; exit 1; }
    d=$(tar tf "$f" | head -1 | cut -d/ -f1)
    [ -d "$SRC/$d" ] || tar xf "$f" -C "$SRC"
    echo "$SRC/$d"
}

openssl() {
    d=$(fetch https://www.openssl.org/source/openssl-1.1.1w.tar.gz cf3098950cb4d853ad95c0841f1f9c6d3dc102dccfcacd521d93925208b76ac8)
    cd "$d"
    make distclean >/dev/null 2>&1 || true
    ./Configure linux-armv4 no-shared no-tests no-async --prefix="$P" --openssldir=/etc/ssl \
        --cross-compile-prefix=arm-linux-gnueabihf- $FLAGS >/dev/null
    make -j$J >/dev/null && make install_sw >/dev/null
}

libusb() {
    d=$(fetch https://github.com/libusb/libusb/releases/download/v1.0.27/libusb-1.0.27.tar.bz2 ffaa41d741a8a3bee244ac8e54a72ea05bf2879663c098c82fc5757853441575)
    cd "$d"
    CFLAGS="$FLAGS" ./configure --host=arm-linux-gnueabihf --prefix="$P" --disable-udev --enable-static --disable-shared >/dev/null
    make -j$J >/dev/null && make install >/dev/null
}

boost() {
    d=$(fetch https://archives.boost.io/release/1.83.0/source/boost_1_83_0.tar.bz2 6478edfe2f3305127cffe8caf73ea0176c53769f4bf1585be237eb30798c3b8e)
    cd "$d"
    echo "using gcc : arm : arm-linux-gnueabihf-g++ ;" > user-config.jam
    [ -x b2 ] || ./bootstrap.sh >/dev/null
    ./b2 -j$J --user-config=user-config.jam toolset=gcc-arm target-os=linux architecture=arm abi=aapcs \
        link=static runtime-link=shared threading=multi variant=release --prefix="$P" \
        --with-system --with-log --with-thread --with-filesystem --with-date_time --with-regex --with-atomic --with-chrono \
        cxxflags="$FLAGS -std=c++17" cflags="$FLAGS" install >/dev/null
}

protobuf() {
    d=$(fetch https://github.com/protocolbuffers/protobuf/releases/download/v21.12/protobuf-cpp-3.21.12.tar.gz 4eab9b524aa5913c6fffb20b2a8abf5ef7f95a80bc0701f3a6dbb4c607f73460)
    rm -rf "$d/build-arm"
    cmake -S "$d" -B "$d/build-arm" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$C/toolchain.cmake" -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$P" -DCMAKE_POSITION_INDEPENDENT_CODE=ON -Dprotobuf_BUILD_TESTS=OFF \
        -Dprotobuf_BUILD_PROTOC_BINARIES=OFF -Dprotobuf_BUILD_SHARED_LIBS=OFF -Dprotobuf_WITH_ZLIB=OFF >/dev/null
    cmake --build "$d/build-arm" -j$J >/dev/null && cmake --install "$d/build-arm" >/dev/null
}

for step in ${*:-openssl libusb boost protobuf}; do
    echo "== $step"
    ( $step )
done
echo "deps in $P"
