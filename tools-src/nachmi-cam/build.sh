#!/bin/sh
# nachmi-cam.so for the unit (build/nachmi-cam.so; open sysroot, glibc 2.4 symbols as the rest) and its self-test on
# the laptop (test.sh). Preloaded into parkaid by bootstart/unit/dropin-parkaid.conf (ADR-0021).
set -e
if [ -f ~/nachmi/env.sh ]; then . ~/nachmi/env.sh >/dev/null 2>&1; fi  # the workspace (none on CI)
D=$(cd "$(dirname "$0")" && pwd)
sh "$D/../../scripts/fetch-open-sysroot.sh" >/dev/null
S=${NACHMI_OPEN:-$HOME/nachmi/work/open-sysroot}/sysroot
mkdir -p "$D/build"
arm-linux-gnueabihf-gcc -std=gnu99 -O2 -Wall -fPIC -shared -fno-stack-protector -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard \
    -U_TIME_BITS -U_FILE_OFFSET_BITS "$D/nachmi-cam.c" -o "$D/build/nachmi-cam.so" --sysroot="$S" -nodefaultlibs \
    -L"$S/lib" -L"$S/usr/lib" -Wl,-rpath-link,"$S/lib:$S/usr/lib" -l:libdl.so.2 -l:libc.so.6
arm-linux-gnueabihf-strip "$D/build/nachmi-cam.so"
readelf -VW "$D/build/nachmi-cam.so" | grep -oE 'GLIBC_[0-9.]+' | sort -u \
  | awk -F_ '{split($2,v,"."); if (v[1]>2 || v[2]>18) {print "needs " $0; bad=1}} END{exit bad}'
echo "built $D/build/nachmi-cam.so ($(wc -c <"$D/build/nachmi-cam.so") bytes)"
