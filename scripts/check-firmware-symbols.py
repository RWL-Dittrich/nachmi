#!/usr/bin/env python3
"""Checks a binary built against the open sysroot (scripts/fetch-open-sysroot.sh) against the unit's firmware:
every library it needs is there, every symbol it takes from them is defined in one of them (with its version, if
the binary asks for one), and every object it copies (R_ARM_COPY) has the same size there. Needs the firmware tree
($NACHMI_ROOTFS), so it runs on the laptop only, not on CI.

usage: check-firmware-symbols.py BINARY [ROOTFS]      exits 1 on any difference
"""
import os, subprocess, sys

def readelf(*args):
    return subprocess.run(["readelf", "-W"] + list(args), check=True, capture_output=True, text=True).stdout

def dynsyms(path):
    """(defined, undefined): defined maps name -> (set of versions, size); undefined maps name -> (version, bind)"""
    defined, undefined = {}, {}
    for line in readelf("--dyn-syms", path).splitlines():
        f = line.split()
        if len(f) < 8 or not f[0].rstrip(":").isdigit():
            continue
        name, ver = (f[7].replace("@@", "@").split("@", 1) + [None])[:2]
        size = int(f[2], 0) if f[2].startswith("0x") else int(f[2])
        if f[6] == "UND":
            if name:
                undefined[name] = (ver, f[4])
        elif f[4] in ("GLOBAL", "WEAK"):
            vers, _ = defined.get(name, (set(), size))
            if ver:
                vers.add(ver)
            defined[name] = (vers, size)
    return defined, undefined

def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    binary = sys.argv[1]
    root = sys.argv[2] if len(sys.argv) > 2 else os.environ.get("NACHMI_ROOTFS", "")
    if not os.path.isdir(root):
        sys.exit("check-firmware-symbols: no firmware tree (NACHMI_ROOTFS)")
    needed = [l.split("[")[1].rstrip("]") for l in readelf("-d", binary).splitlines() if "(NEEDED)" in l]
    libs, bad = {}, []
    for n in needed:
        p = next((os.path.join(root, d, n) for d in ("lib", "usr/lib") if os.path.exists(os.path.join(root, d, n))), None)
        if not p:
            bad.append("library %s is not in the firmware" % n)
            continue
        libs[n] = dynsyms(os.path.realpath(p))[0]
    own, wanted = dynsyms(binary)
    for name, (ver, bind) in sorted(wanted.items()):
        hits = [d[name] for d in libs.values() if name in d]
        if not hits:
            if bind != "WEAK":
                bad.append("%s%s: in none of the firmware's libraries" % (name, "@" + ver if ver else ""))
        elif ver and all(h[0] and ver not in h[0] for h in hits):
            bad.append("%s@%s: the firmware has only %s" % (name, ver, sorted(set().union(*[h[0] for h in hits]))))
    for line in readelf("-r", binary).splitlines():
        f = line.split()
        if len(f) >= 5 and f[2] == "R_ARM_COPY":
            name = f[4].split("@")[0]
            fw = [d[name][1] for d in libs.values() if name in d]
            if fw and own.get(name, (None, None))[1] != fw[0]:
                bad.append("%s: copied with %s bytes, the firmware's is %d" % (name, own.get(name, (0, "?"))[1], fw[0]))
    for b in bad:
        print(b)
    print("check-firmware-symbols: %s (%d symbols from %d libraries)" % ("FAIL" if bad else "OK", len(wanted), len(libs)))
    sys.exit(1 if bad else 0)

if __name__ == "__main__":
    main()
