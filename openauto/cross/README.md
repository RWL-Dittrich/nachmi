# aasdk for the unit (cross-build)

`aasdk/` (at the top of the repo) is our fork of opencardev/aasdk, a submodule, branch `nachmi` (`newdev` plus our changes: static
build, sensor 23 for the EV energy model, no send after the session ended). This folder cross-builds aasdk
for the unit (i.MX6, glibc 2.18, kernel 3.10, the unit's own libstdc++ is gcc 4.8's) with Ubuntu's
arm-linux-gnueabihf gcc 13. Findings: `notes/openauto.md`.

1. `sh build-deps.sh`: OpenSSL 1.1.1w, libusb 1.0.27 (no udev), Boost 1.83, protobuf 3.21.12, static, into `prefix/`.
   Needs `cmake ninja-build protobuf-compiler` (protoc 3.21.12) on the laptop.
2. `sh build-aasdk.sh`: builds `build-aasdk/lib/libaasdk.a` + `libaap_protobuf.a`.
3. `linktest/`: `cmake -S linktest -B linktest/build -G Ninja -DCMAKE_TOOLCHAIN_FILE=$PWD/toolchain.cmake &&
   cmake --build linktest/build`, then `run-arm linktest/build/linktest` prints `linktest: OK` (libusb_init fails
   under qemu: no USB there).

How C++17 runs on glibc 2.18 (`toolchain.cmake`, `glibc-compat.c`):
- libstdc++/libgcc linked statically; everything compiled with `-U_TIME_BITS -U_FILE_OFFSET_BITS` (32-bit time).
- `glibc-compat.c` supplies what Ubuntu's static libstdc++ and the glibc 2.39 headers reference but 2.18 lacks
  (64-bit-time and `__isoc23_*` functions, `__libc_single_threaded`, `getentropy`, the `libc_nonshared.a` wrappers
  `stat`/`fstat`/`atexit`/`pthread_atfork`), and wraps `__libc_start_main` so global constructors run (the sysroot's
  glibc 2.39 `crt1.o` passes no init function; 2.18 then runs none).
- libpthread, libdl, librt linked by name; the sysroot got `usr/lib/libm.so -> ../../lib/libm.so.6`.
