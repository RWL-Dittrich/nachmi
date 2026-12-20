#!/bin/sh
# Cross-builds OpenSSH 9.6p1's sftp-server alone for the unit, build/sftp-server: Dropbear has no SFTP server of
# its own, and tabby's file transfer needs one. Dropbear runs it as /tmp/nachmi/sftp-server (tools-src/dropbear,
# SFTPSERVER_PATH). Plain C for the unit's glibc 2.18 (open sysroot) like tools-src/dropbear/build.sh, with
# openauto/cross's glibc-compat.c; no OpenSSL or zlib (sftp-server needs neither).
set -e
D=$(cd "$(dirname "$0")" && pwd)
W=~/nachmi/work/openssh
sh "$D/../../scripts/fetch-open-sysroot.sh" >/dev/null
S=${NACHMI_OPEN:-$HOME/nachmi/work/open-sysroot}/sysroot  # scripts/fetch-open-sysroot.sh: no firmware file
V=openssh-9.6p1
mkdir -p "$W" "$D/build"
[ -f "$W/$V.tar.gz" ] || curl -sSL -o "$W/$V.tar.gz" https://cdn.openbsd.org/pub/OpenBSD/OpenSSH/portable/$V.tar.gz
# SHA256 from https://www.openssh.com/txt/release-9.6 (published there in base64)
echo "910211c07255a8c5ad654391b40ee59800710dd8119dd5362de09385aa7a777c  $W/$V.tar.gz" | sha256sum -c --quiet
rm -rf "$W/$V"; tar xzf "$W/$V.tar.gz" -C "$W"
cd "$W/$V"
# openauto/cross/glibc-compat.c: the newer glibc symbols Ubuntu's headers ask for, on top of the unit's 2.18
arm-linux-gnueabihf-gcc -O2 -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard -U_TIME_BITS -U_FILE_OFFSET_BITS -fno-stack-protector -fPIC \
    -c "$D/../../openauto/cross/glibc-compat.c" -o "$W/glibc-compat.o"
# no _FORTIFY_SOURCE: its __*_chk variants (e.g. __explicit_bzero_chk) are newer than glibc 2.18
# Ubuntu's cross gcc also sees the laptop's /usr/include: its sha2.h (libmd) clashes with OpenSSH's own SHA-2
ac_cv_header_sha2_h=no \
CFLAGS="-O2 -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard -fno-stack-protector -U_TIME_BITS -U_FILE_OFFSET_BITS -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0" \
LIBS="$W/glibc-compat.o" \
LDFLAGS="-Wl,--wrap=__libc_start_main --sysroot=$S -L$S/lib -L$S/usr/lib -Wl,-rpath-link,$S/lib:$S/usr/lib -Wl,--dynamic-linker=/lib/ld-linux-armhf.so.3" \
./configure --host=arm-linux-gnueabihf --without-openssl --without-zlib --without-pam --without-selinux \
    --without-stackprotect --without-hardening --disable-lastlog --disable-utmp --disable-wtmp >/dev/null
make -j"$(nproc)" sftp-server >"$W/make.log" 2>&1 || { grep -E "error:|Error [0-9]|undefined reference" "$W/make.log" | head -15; exit 1; }
arm-linux-gnueabihf-strip -o "$D/build/sftp-server" sftp-server
readelf -VW "$D/build/sftp-server" | grep -oE 'GLIBC_[0-9.]+' | sort -uV | tail -1 \
  | awk -F_ '{split($2,v,"."); if (v[1]>2 || v[2]>18) {print "needs " $0; exit 1}}'
ls -la "$D/build/sftp-server"
