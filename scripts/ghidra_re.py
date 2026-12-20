#!/usr/bin/env python3
"""Ghidra-powered reverse engineering helper.

Subcommands:
  analyze    import + auto-analyze a binary, export metadata/strings/functions
  info       show program summary
  list       list functions (regex filter)
  strings    list defined strings (regex filter)
  decompile  decompile a function (by name/address) or the whole program
  xrefs      show references to a symbol or address
  search     search function names and strings

Projects live in  work/projects/<name>/<name>.gpr
Exports live in   work/exports/<name>/
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import subprocess
import sys
import fcntl
from pathlib import Path

ROOT = Path(__file__).absolute().parent.parent  # the workspace (~/nachmi), through its scripts link: not resolve()
TOOLS = ROOT / "tools"
GHIDRA = TOOLS / "ghidra"
JAVA_HOME = TOOLS / "jdk25"
PROJECTS = ROOT / "work" / "projects"
EXPORTS = ROOT / "work" / "exports"

os.environ.setdefault("GHIDRA_INSTALL_DIR", str(GHIDRA))
os.environ.setdefault("JAVA_HOME", str(JAVA_HOME))

JAVA_IMPORTS = False


def _start_ghidra(verbose: bool = False):
    global JAVA_IMPORTS
    if JAVA_IMPORTS:
        return
    import pyghidra

    pyghidra.start(verbose=verbose)
    JAVA_IMPORTS = True


def safe_name(binary: Path) -> str:
    digest = hashlib.sha1(str(binary.resolve()).encode()).hexdigest()[:8]
    stem = re.sub(r"[^A-Za-z0-9._-]+", "_", binary.name).strip("._") or "binary"
    return f"{stem}_{digest}"


def project_paths(binary: Path):
    name = safe_name(binary)
    return PROJECTS / name, EXPORTS / name, name


def run_headless(binary: Path, force: bool = False) -> tuple[Path, Path, str]:
    binary = binary.resolve()
    if not binary.exists():
        sys.exit(f"error: no such file: {binary}")
    proj_dir, export_dir, name = project_paths(binary)
    meta_file = proj_dir / "meta.json"
    gpr = proj_dir / f"{name}.gpr"

    if gpr.exists() and meta_file.exists() and not force:
        print(f"[=] already analyzed: {gpr}", file=sys.stderr)
        return proj_dir, export_dir, name

    proj_dir.mkdir(parents=True, exist_ok=True)
    export_dir.mkdir(parents=True, exist_ok=True)
    log = export_dir / "analyze.log"
    cmd = [
        str(GHIDRA / "support" / "analyzeHeadless"),
        str(proj_dir),
        name,
        "-import", str(binary),
        "-overwrite",
    ]

    env = os.environ.copy()
    env["JAVA_HOME"] = str(JAVA_HOME)
    print(f"[*] analyzing {binary.name} -> {proj_dir}", file=sys.stderr)
    print(f"    log: {log}", file=sys.stderr)
    with open(log, "w") as logf:
        rc = subprocess.call(cmd, stdout=logf, stderr=subprocess.STDOUT, env=env)
    if rc != 0:
        sys.exit(f"error: analyzeHeadless failed (exit {rc}); see {log}")

    meta = {
        "binary": str(binary),
        "name": name,
        "project": str(gpr),
        "program_path": f"/{binary.name}",
        "analyzed": True,
    }
    meta_file.write_text(json.dumps(meta, indent=2))
    print(f"[+] project: {gpr}", file=sys.stderr)
    return proj_dir, export_dir, name


def load_meta(binary: Path) -> dict:
    proj_dir, _, name = project_paths(binary.resolve())
    meta_file = proj_dir / "meta.json"
    if not meta_file.exists():
        sys.exit(f"error: not analyzed yet: {binary}\n       run: ghidra-re analyze {binary}")
    return json.loads(meta_file.read_text())


def open_program(binary: Path):
    """Return (program, project) context manager pieces. Caller must close project."""
    import pyghidra

    _start_ghidra()
    meta = load_meta(binary)
    proj_dir, _, name = project_paths(binary.resolve())
    project = pyghidra.open_project(str(proj_dir), name, create=False)
    ctx = pyghidra.program_context(project, meta["program_path"])
    return project, ctx


def _function_iter(program):
    return program.getFunctionManager().getFunctions(True)


def _find_function(program, needle: str):
    fm = program.getFunctionManager()
    needle = needle.strip()
    if needle.lower().startswith("0x") or re.fullmatch(r"[0-9a-fA-F]{6,}", needle):
        addr = program.getAddressFactory().getAddress(needle)
        if addr is not None:
            f = fm.getFunctionContaining(addr) or fm.getFunctionAt(addr)
            if f:
                return f
    exact = []
    ci_exact = []
    partial = []
    for f in _function_iter(program):
        n = f.getName()
        if n == needle:
            exact.append(f)
        elif n.lower() == needle.lower():
            ci_exact.append(f)
        elif needle.lower() in n.lower():
            partial.append(f)
    hits = exact or ci_exact or partial
    if not hits:
        return None
    if not (exact or ci_exact):
        print(f"[!] no exact match for '{needle}', using partial match {hits[0].getName()}", file=sys.stderr)
    elif len(hits) > 1:
        print(f"[!] {len(hits)} functions match '{needle}', using {hits[0].getName()}", file=sys.stderr)
    return hits[0]


def _decompile(program, function, timeout=120):
    from ghidra.app.decompiler import DecompInterface
    from ghidra.util.task import ConsoleTaskMonitor

    di = DecompInterface()
    di.openProgram(program)
    res = di.decompileFunction(function, timeout, ConsoleTaskMonitor())
    if res is None or res.getDecompiledFunction() is None:
        return None
    return res.getDecompiledFunction().getC()


def _func_record(f) -> dict:
    try:
        size = f.getBody().getNumAddresses()
    except Exception:
        size = 0
    return {
        "name": f.getName(),
        "address": str(f.getEntryPoint()),
        "size": size,
        "namespace": str(f.getParentNamespace().getName()),
        "external": bool(f.isExternal()),
        "thunk": bool(f.isThunk()),
        "params": len(f.getParameters()),
    }


def cmd_analyze(args):
    binary = Path(args.binary)
    proj_dir, export_dir, name = run_headless(binary, force=args.force)

    project, ctx = open_program(binary)
    try:
        with ctx as program:
            functions = [_func_record(f) for f in _function_iter(program)]
            functions.sort(key=lambda x: int(x["address"], 16))

            from ghidra.program.model.data import AbstractStringDataType
            strings = []
            for d in program.getListing().getDefinedData(True):
                try:
                    if not isinstance(d.getDataType(), AbstractStringDataType):
                        continue
                    strings.append({
                        "address": str(d.getAddress()),
                        "length": int(d.getLength()),
                        "value": str(d.getValue()),
                    })
                except Exception:
                    continue

            info = {
                "binary": str(binary.resolve()),
                "program": program.getName(),
                "language": str(program.getLanguage().getLanguageID()),
                "compiler": str(program.getCompilerSpec().getCompilerSpecID()),
                "image_base": str(program.getImageBase()),
                "functions": len(functions),
                "strings": len(strings),
            }
            imports = []
            for sym in program.getSymbolTable().getExternalSymbols():
                try:
                    imports.append({"name": sym.getName(), "address": str(sym.getAddress())})
                except Exception:
                    pass
    finally:
        project.close()

    (export_dir / "functions.json").write_text(json.dumps(functions, indent=1))
    (export_dir / "strings.json").write_text(json.dumps(strings, indent=1))
    (export_dir / "imports.json").write_text(json.dumps(imports, indent=1))
    (export_dir / "info.json").write_text(json.dumps(info, indent=2))

    print(json.dumps(info, indent=2))
    print(f"[+] exports: {export_dir}", file=sys.stderr)
    print(f"    functions.json strings.json imports.json info.json", file=sys.stderr)


def cmd_info(args):
    binary = Path(args.binary)
    info_file = EXPORTS / safe_name(binary.resolve()) / "info.json"
    if info_file.exists():
        print(info_file.read_text())
        return
    project, ctx = open_program(binary)
    try:
        with ctx as program:
            print(json.dumps({
                "binary": str(binary.resolve()),
                "program": program.getName(),
                "language": str(program.getLanguage().getLanguageID()),
                "compiler": str(program.getCompilerSpec().getCompilerSpecID()),
                "image_base": str(program.getImageBase()),
                "functions": program.getFunctionManager().getFunctionCount(),
            }, indent=2))
    finally:
        project.close()


def cmd_list(args):
    binary = Path(args.binary)
    fn_file = EXPORTS / safe_name(binary.resolve()) / "functions.json"
    funcs = None
    if fn_file.exists() and not args.live:
        funcs = json.loads(fn_file.read_text())
    if funcs is None:
        project, ctx = open_program(binary)
        try:
            with ctx as program:
                funcs = [_func_record(f) for f in _function_iter(program)]
        finally:
            project.close()
    if args.filter:
        rx = re.compile(args.filter, re.I)
        funcs = [f for f in funcs if rx.search(f["name"]) or rx.search(f["address"])]
    if args.json:
        print(json.dumps(funcs, indent=1))
        return
    for f in funcs:
        flags = "".join(c for c, on in (("E", f.get("external")), ("T", f.get("thunk"))) if on)
        print(f"{f['address']:>12}  {f['size']:>7}  {f['name']}{(' [' + flags + ']') if flags else ''}")


def cmd_strings(args):
    binary = Path(args.binary)
    sfile = EXPORTS / safe_name(binary.resolve()) / "strings.json"
    strings = None
    if sfile.exists() and not args.live:
        strings = json.loads(sfile.read_text())
    if strings is None:
        project, ctx = open_program(binary)
        try:
            with ctx as program:
                from ghidra.program.model.data import AbstractStringDataType
                strings = [{"address": str(d.getAddress()), "length": int(d.getLength()),
                            "value": str(d.getValue())}
                           for d in program.getListing().getDefinedData(True)
                           if isinstance(d.getDataType(), AbstractStringDataType)]
        finally:
            project.close()
    if args.filter:
        rx = re.compile(args.filter, re.I)
        strings = [s for s in strings if rx.search(s["value"])]
    if args.min_length:
        strings = [s for s in strings if s["length"] >= args.min_length]
    if args.json:
        print(json.dumps(strings, indent=1))
        return
    for s in strings:
        print(f"{s['address']:>12}  {s['length']:>4}  {s['value']!r}")


def cmd_decompile(args):
    binary = Path(args.binary)
    project, ctx = open_program(binary)
    try:
        with ctx as program:
            if args.all:
                funcs = [f for f in _function_iter(program)
                         if not f.isExternal() and not f.isThunk()]
                if args.limit:
                    funcs = funcs[: args.limit]
                out = []
                total = len(funcs)
                for i, f in enumerate(funcs, 1):
                    code = _decompile(program, f, args.timeout)
                    header = f"/* {f.getName()} @ {f.getEntryPoint()} (size {f.getBody().getNumAddresses()}) */"
                    out.append(header)
                    out.append(code if code else "/* decompilation failed */")
                    out.append("")
                    if i % 50 == 0 or i == total:
                        print(f"[*] {i}/{total} functions", file=sys.stderr)
                text = "\n".join(out)
                if args.out:
                    Path(args.out).write_text(text)
                    print(f"[+] wrote {args.out} ({total} functions)", file=sys.stderr)
                else:
                    print(text)
                return
            if not args.func and not args.addr:
                sys.exit("error: give --func NAME, --addr 0xADDR, or --all")
            f = _find_function(program, args.addr or args.func)
            if f is None:
                sys.exit(f"error: function not found: {args.func or args.addr}")
            code = _decompile(program, f, args.timeout)
            if code is None:
                sys.exit(f"error: decompilation failed for {f.getName()} @ {f.getEntryPoint()}")
            header = f"/* {f.getName()} @ {f.getEntryPoint()} (size {f.getBody().getNumAddresses()}) */\n"
            text = header + code
            if args.out:
                Path(args.out).write_text(text)
                print(f"[+] wrote {args.out}", file=sys.stderr)
            else:
                print(text)
    finally:
        project.close()


def _resolve_target(program, target: str):
    fm = program.getFunctionManager()
    if target.lower().startswith("0x") or re.fullmatch(r"[0-9a-fA-F]{6,}", target):
        return program.getAddressFactory().getAddress(target)
    f = _find_function(program, target)
    if f is not None:
        return f.getEntryPoint()
    syms = list(program.getSymbolTable().getSymbols(target))
    if len(syms) == 1:
        return syms[0].getAddress()
    return None


def cmd_xrefs(args):
    binary = Path(args.binary)
    project, ctx = open_program(binary)
    try:
        with ctx as program:
            addr = _resolve_target(program, args.target)
            if addr is None:
                sys.exit(f"error: cannot resolve target: {args.target}")
            fm = program.getFunctionManager()
            refs = list(program.getReferenceManager().getReferencesTo(addr))
            print(f"[*] {len(refs)} reference(s) to {args.target} @ {addr}")
            for ref in refs:
                frm = ref.getFromAddress()
                f = fm.getFunctionContaining(frm)
                fname = f.getName() if f else "?"
                print(f"{frm}  {str(ref.getReferenceType()):<16} {fname}")
    finally:
        project.close()


def cmd_search(args):
    binary = Path(args.binary)
    name = safe_name(binary.resolve())
    rx = re.compile(args.pattern, re.I)
    fn_file = EXPORTS / name / "functions.json"
    sfile = EXPORTS / name / "strings.json"
    if not fn_file.exists() or not sfile.exists():
        sys.exit(f"error: not analyzed yet: {binary}\n       run: ghidra-re analyze {binary}")
    funcs = [f for f in json.loads(fn_file.read_text()) if rx.search(f["name"])]
    strings = [s for s in json.loads(sfile.read_text()) if rx.search(s["value"])]
    print(f"== functions ({len(funcs)}) ==")
    for f in funcs:
        print(f"{f['address']:>12}  {f['size']:>7}  {f['name']}")
    print(f"== strings ({len(strings)}) ==")
    for s in strings:
        print(f"{s['address']:>12}  {s['length']:>4}  {s['value']!r}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)

    p = sub.add_parser("analyze", help="import + analyze a binary")
    p.add_argument("binary")
    p.add_argument("--force", action="store_true", help="re-analyze even if project exists")
    p.set_defaults(handler=cmd_analyze)

    p = sub.add_parser("info", help="program summary")
    p.add_argument("binary")
    p.set_defaults(handler=cmd_info)

    p = sub.add_parser("list", help="list functions")
    p.add_argument("binary")
    p.add_argument("--filter", help="regex on name/address")
    p.add_argument("--json", action="store_true")
    p.add_argument("--live", action="store_true", help="query Ghidra instead of cached exports")
    p.set_defaults(handler=cmd_list)

    p = sub.add_parser("strings", help="list defined strings")
    p.add_argument("binary")
    p.add_argument("--filter", help="regex on string value")
    p.add_argument("--min-length", type=int, default=0)
    p.add_argument("--json", action="store_true")
    p.add_argument("--live", action="store_true")
    p.set_defaults(handler=cmd_strings)

    p = sub.add_parser("decompile", help="decompile function(s) to C")
    p.add_argument("binary")
    p.add_argument("--func", help="function name (exact, then substring)")
    p.add_argument("--addr", help="address inside/at function, e.g. 0x1234")
    p.add_argument("--all", action="store_true", help="decompile every non-thunk function")
    p.add_argument("--limit", type=int, default=0, help="max functions with --all")
    p.add_argument("--timeout", type=int, default=120, help="per-function timeout seconds")
    p.add_argument("--out", help="write output to file")
    p.set_defaults(handler=cmd_decompile)

    p = sub.add_parser("xrefs", help="references to a symbol or address")
    p.add_argument("binary")
    p.add_argument("target")
    p.set_defaults(handler=cmd_xrefs)

    p = sub.add_parser("search", help="regex search over cached function names and strings")
    p.add_argument("binary")
    p.add_argument("pattern")
    p.set_defaults(handler=cmd_search)

    args = ap.parse_args()
    # Serialize access per binary: Ghidra projects only allow one process.
    binary = Path(getattr(args, "binary", ".")).resolve()
    proj_dir, _, _ = project_paths(binary)
    proj_dir.mkdir(parents=True, exist_ok=True)
    with open(proj_dir / ".re.lock", "w") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        args.handler(args)


if __name__ == "__main__":
    main()
