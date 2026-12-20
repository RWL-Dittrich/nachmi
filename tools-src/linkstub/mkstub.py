#!/usr/bin/env python3
"""Link stub of an ARM shared library: the same soname and exported symbols (name, kind, binding, object size), no
code and no symbol versions. Linking against it gives the same binary as linking against the library itself, which
must stay out of the build (the unit's Qt, wayland, ...): the open sysroot (scripts/fetch-open-sysroot.sh) makes its
stubs from Ubuntu's builds of the same libraries. Object sizes matter (copy relocations), code does not.

usage: mkstub.py LIB[,LIB...] SONAME OUT.so        needs arm-linux-gnueabihf-gcc and readelf on PATH
  Several libraries give one stub with all their symbols (the unit's Vivante libEGL also exports wl_egl_*). A LIB
  ending in .names is a list of function names, one per line (# comments): for a library no open package has.
"""
import subprocess, sys, tempfile, os

def names(path):
    return {l.split("#")[0].strip(): ("FUNC", "GLOBAL", 0) for l in open(path) if l.split("#")[0].strip()}

def symbols(lib):
    if lib.endswith(".names"):
        return names(lib)
    out = subprocess.run(["readelf", "-W", "--dyn-syms", lib], check=True, capture_output=True, text=True).stdout
    seen = {}
    for line in out.splitlines():
        f = line.split()
        # Num: Value Size Type Bind Vis Ndx Name
        if len(f) < 8 or not f[0].rstrip(":").isdigit() or f[6] == "UND":
            continue
        typ, bind, name = f[3], f[4], f[7]
        if bind not in ("GLOBAL", "WEAK") or typ not in ("FUNC", "OBJECT", "NOTYPE"):
            continue
        if "@" in name:
            if "@@" not in name:
                continue  # an older, hidden version of a symbol: the default one is listed too
            name = name.split("@")[0]
        size = int(f[2], 0) if f[2].startswith("0x") else int(f[2])
        seen[name] = (typ, bind, size)
    return seen

def stub_asm(syms):
    lines = [".syntax unified", ".arm"]
    for name, (typ, bind, size) in sorted(syms.items()):
        q = '"%s"' % name
        if typ == "OBJECT":
            lines += [".data", ".balign 8"]
        else:
            lines += [".text", ".balign 4"]
        lines.append((".weak %s" if bind == "WEAK" else ".globl %s") % q)
        if typ == "OBJECT":
            lines += [".type %s, %%object" % q, ".size %s, %d" % (q, size), "%s:" % q, ".space %d" % max(size, 1)]
        else:
            lines += [".type %s, %%function" % q, "%s:" % q, "bx lr"]
    return "\n".join(lines) + "\n"

def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    libs, soname, out = sys.argv[1:]
    syms = {}
    for lib in libs.split(","):
        syms.update(symbols(lib))
    if not syms:
        sys.exit("mkstub: no exported symbols in %s" % libs)
    with tempfile.TemporaryDirectory() as d:
        s = os.path.join(d, "stub.S")
        open(s, "w").write(stub_asm(syms))
        subprocess.run(["arm-linux-gnueabihf-gcc", "-shared", "-nostdlib", "-Wl,-soname," + soname, "-o", out, s],
                       check=True)
    # self-check: the stub exports what the library does, with the same object sizes
    got = symbols(out)
    bad = [n for n, (t, b, sz) in syms.items() if n not in got or (t == "OBJECT" and got[n][2] != sz)]
    if bad:
        sys.exit("mkstub: %d symbols differ in the stub, first: %s" % (len(bad), bad[0]))
    print("%s: %d symbols, soname %s" % (out, len(syms), soname))

if __name__ == "__main__":
    main()
