#!/bin/sh
# sigsweep for the unit (build/sigsweep, for its libdbus 1.8.13 / glibc 2.18; open sysroot) and for the laptop (build/sigsweep-host).
# Uses the host's dbus headers; sigsweep.c avoids the arch-dependent 64-bit typedefs. -U_TIME_BITS: Ubuntu's armhf
# compiler defaults to 64-bit time (__localtime64_r ...), which the unit's glibc 2.18 lacks.
set -e
if [ -f ~/nachmi/env.sh ]; then . ~/nachmi/env.sh >/dev/null 2>&1; fi  # the workspace (none on CI)
D=$(cd "$(dirname "$0")" && pwd)
sh "$D/../../scripts/fetch-open-sysroot.sh" >/dev/null
S=${NACHMI_OPEN:-$HOME/nachmi/work/open-sysroot}/sysroot  # scripts/fetch-open-sysroot.sh: no firmware file
mkdir -p "$D/build"
INC="-I/usr/include/dbus-1.0 -I/usr/lib/x86_64-linux-gnu/dbus-1.0/include"
arm-linux-gnueabihf-gcc -std=gnu99 -O2 -fno-stack-protector -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard -U_TIME_BITS -U_FILE_OFFSET_BITS $INC \
    "$D/sigsweep.c" -o "$D/build/sigsweep" --sysroot="$S" -nodefaultlibs -L"$S/lib" -L"$S/usr/lib" \
    -Wl,-rpath-link,"$S/lib:$S/usr/lib" -Wl,--dynamic-linker=/lib/ld-linux-armhf.so.3 -l:libdbus-1.so.3 -l:libgcc_s.so.1 -l:libc.so.6
readelf -VW "$D/build/sigsweep" | grep -oE 'GLIBC_[0-9.]+' | sort -u \
  | awk -F_ '{split($2,v,"."); if (v[1]>2 || v[2]>18) {print "needs " $0; bad=1}} END{exit bad}'
gcc -std=gnu99 -O2 $INC "$D/sigsweep.c" -o "$D/build/sigsweep-host" -ldbus-1
echo "built $D/build/sigsweep (unit) and build/sigsweep-host"
