#!/bin/sh
# Builds vpudec for the unit: libimxvpuapi 0.10.3's decode example (libimxvpuapi/ at the top of the repo, LGPL) on the unit's
# libvpu.so.4 as ../vpu-abi declares it (our own declarations; decoder only, IMXVPUAPI_NO_ENCODER).
# Plain C for the unit's glibc 2.18, like newhmi/build.sh (open sysroot). Usage on the unit: vpudec -i in.h264 -o out.yuv
# (decodes every frame on the VPU, writes raw I420 frames; nachmi.cmd's AA run uses it on the phone's video).
set -e
D=$(cd "$(dirname "$0")" && pwd)
V=$(cd "$(dirname "$0")/../../.." && pwd)/libimxvpuapi
sh "$D/../../../scripts/fetch-open-sysroot.sh" >/dev/null
S=${NACHMI_OPEN:-$HOME/nachmi/work/open-sysroot}/sysroot
mkdir -p "$D/../build"
arm-linux-gnueabihf-gcc -std=gnu99 -O2 -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard -fno-stack-protector \
    -U_TIME_BITS -U_FILE_OFFSET_BITS -DIMXVPUAPI_NO_ENCODER -I"$D/include" \
    -I"$V" -I"$V/imxvpuapi" -I"$D/../vpu-abi" \
    "$V/imxvpuapi/imxvpuapi.c" "$V/imxvpuapi/imxvpuapi_parse_jpeg.c" \
    "$V/imxvpuapi/imxvpuapi_vpulib.c" "$V/example/main.c" "$V/example/h264_utils.c" "$V/example/decode-example.c" \
    -o "$D/../build/vpudec" --sysroot="$S" -nodefaultlibs -L"$S/lib" -L"$S/usr/lib" \
    -Wl,-rpath-link,"$S/lib:$S/usr/lib" -Wl,--dynamic-linker=/lib/ld-linux-armhf.so.3 \
    -l:libvpu.so.4 -l:libpthread.so.0 -l:libc.so.6 -lgcc
readelf -VW "$D/../build/vpudec" | grep -oE 'GLIBC_[0-9.]+' | sort -uV | tail -1 \
  | awk -F_ '{split($2,v,"."); if (v[1]>2 || v[2]>18) {print "needs " $0; exit 1}}'
ls -la "$D/../build/vpudec"
