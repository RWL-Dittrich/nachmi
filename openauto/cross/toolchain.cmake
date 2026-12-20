# Cross-build for the unit (i.MX6, glibc 2.18, kernel 3.10) with Ubuntu's arm-linux-gnueabihf gcc 13, as
# newhmi/build.sh: Ubuntu's glibc headers with 32-bit time, the open sysroot to link against (scripts/
# fetch-open-sysroot.sh: Ubuntu's glibc and stubs of the unit's libraries; the build scripts fetch it first). C++17 needs a
# newer libstdc++ than the unit's 6.0.19, so libstdc++ and libgcc are linked statically; glibc-compat.o (cross/
# glibc-compat.c) supplies the newer glibc symbols they reference. Third-party libraries come from cross/prefix.
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR arm)
set(CMAKE_C_COMPILER arm-linux-gnueabihf-gcc)
set(CMAKE_CXX_COMPILER arm-linux-gnueabihf-g++)

if(DEFINED ENV{NACHMI_OPEN})
    set(NACHMI_SYSROOT $ENV{NACHMI_OPEN}/sysroot)
else()
    set(NACHMI_SYSROOT $ENV{HOME}/nachmi/work/open-sysroot/sysroot)
endif()
set(NACHMI_PREFIX ${CMAKE_CURRENT_LIST_DIR}/prefix)
set(NACHMI_COMPAT ${CMAKE_CURRENT_LIST_DIR}/prefix/lib/glibc-compat.o)

set(_flags "-march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard -U_TIME_BITS -U_FILE_OFFSET_BITS -fno-stack-protector -pthread")
set(CMAKE_C_FLAGS_INIT "${_flags}")
set(CMAKE_CXX_FLAGS_INIT "${_flags}")
set(_link "--sysroot=${NACHMI_SYSROOT} -pthread -L${NACHMI_SYSROOT}/lib -L${NACHMI_SYSROOT}/usr/lib -Wl,-rpath-link,${NACHMI_SYSROOT}/lib:${NACHMI_SYSROOT}/usr/lib -Wl,--dynamic-linker=/lib/ld-linux-armhf.so.3 -static-libstdc++ -static-libgcc -Wl,--wrap=__libc_start_main ${NACHMI_COMPAT}")
set(CMAKE_EXE_LINKER_FLAGS_INIT "${_link}")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "${_link}")

# Libraries: our prefix first, then the open sysroot. Programs (protoc) from the laptop.
set(CMAKE_FIND_ROOT_PATH ${NACHMI_PREFIX} ${NACHMI_SYSROOT})
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE BOTH)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
set(CMAKE_PREFIX_PATH ${NACHMI_PREFIX})
# g++ adds -lm itself: the open sysroot has usr/lib/libm.so -> ../../lib/libm.so.6 (else Ubuntu's libm is taken).
# glibc 2.18 keeps threads in libpthread (gcc 13's -pthread no longer adds it); at the end, after libstdc++.a
set(CMAKE_C_STANDARD_LIBRARIES_INIT "-Wl,--no-as-needed -l:libpthread.so.0 -l:libdl.so.2 -l:librt.so.1 -Wl,--as-needed")
set(CMAKE_CXX_STANDARD_LIBRARIES_INIT "-Wl,--no-as-needed -l:libpthread.so.0 -l:libdl.so.2 -l:librt.so.1 -Wl,--as-needed")
