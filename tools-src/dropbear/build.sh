#!/bin/sh
# Cross-builds Dropbear 2022.83 (SSH server) for the unit as one multi-call binary, build/dropbear
# (dropbear + dropbearkey), for the unit's glibc 2.18 like newhmi/build.sh (open sysroot). Used by the HMI's developer
# settings (newhmi/scripts/devnet.sh): the unit has no SSH server of its own.
# Needs: the open sysroot's links usr/lib/libcrypt.so (crypt) and usr/lib/libutil.so (openpty);
# openauto/cross's glibc-compat.c (Ubuntu's headers turn strtol & co. into
# __isoc23_* and fcntl into fcntl64, which glibc 2.18 lacks). /dev/ptmx is given to configure, which cannot check
# device files when cross compiling: without openpty and ptmx dev2 logged in but got "PTY allocation request failed".
set -e
D=$(cd "$(dirname "$0")" && pwd)
W=~/nachmi/work/dropbear
sh "$D/../../scripts/fetch-open-sysroot.sh" >/dev/null
S=${NACHMI_OPEN:-$HOME/nachmi/work/open-sysroot}/sysroot  # scripts/fetch-open-sysroot.sh: no firmware file
V=dropbear-2022.83
mkdir -p "$W" "$D/build"
[ -f "$W/$V.tar.bz2" ] || curl -sSL -o "$W/$V.tar.bz2" https://matt.ucc.asn.au/dropbear/releases/$V.tar.bz2
echo "bc5a121ffbc94b5171ad5ebe01be42746d50aa797c9549a4639894a16749443b  $W/$V.tar.bz2" | sha256sum -c --quiet
rm -rf "$W/$V"; tar xjf "$W/$V.tar.bz2" -C "$W"
cd "$W/$V"
# openauto/cross/glibc-compat.c: the newer glibc symbols Ubuntu's headers ask for, on top of the unit's 2.18
arm-linux-gnueabihf-gcc -O2 -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard -U_TIME_BITS -U_FILE_OFFSET_BITS -fno-stack-protector -fPIC \
    -c "$D/../../openauto/cross/glibc-compat.c" -o "$W/glibc-compat.o"
# host keys and the pid file live where nachmi puts them (devnet.sh passes -r/-P); no lastlog/utmp writes
cat > localoptions.h <<'EOH'
#define DROPBEAR_SVR_PASSWORD_AUTH 1
#define DROPBEAR_SVR_PUBKEY_AUTH 1
#define DROPBEAR_X11FWD 0
#define DO_MOTD 0
/* tabby's file transfer: OpenSSH's sftp-server (tools-src/sftp-server) next to the HMI on the unit */
#define DROPBEAR_SFTPSERVER 1
#define SFTPSERVER_PATH "/tmp/nachmi/sftp-server"
EOH
CFLAGS="-O2 -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard -fno-stack-protector -U_TIME_BITS -U_FILE_OFFSET_BITS" \
ac_cv_file___dev_ptmx=yes ac_cv_file___dev_ptc=no \
LIBS="$W/glibc-compat.o" \
LDFLAGS="-Wl,--wrap=__libc_start_main --sysroot=$S -L$S/lib -L$S/usr/lib -Wl,-rpath-link,$S/lib:$S/usr/lib -Wl,--dynamic-linker=/lib/ld-linux-armhf.so.3" \
./configure --host=arm-linux-gnueabihf --disable-zlib --disable-lastlog --disable-utmp --disable-utmpx \
    --disable-wtmp --disable-wtmpx --disable-pututline --disable-pututxline --disable-harden >/dev/null
make -j"$(nproc)" PROGRAMS="dropbear dropbearkey" MULTI=1 >/dev/null
arm-linux-gnueabihf-strip -o "$D/build/dropbear" dropbearmulti
readelf -VW "$D/build/dropbear" | grep -oE 'GLIBC_[0-9.]+' | sort -uV | tail -1 \
  | awk -F_ '{split($2,v,"."); if (v[1]>2 || v[2]>18) {print "needs " $0; exit 1}}'
ls -la "$D/build/dropbear"
