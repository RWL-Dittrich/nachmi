# ADR-0019: Build the unit's HMI against an open sysroot and our own IVI protocol code

- **Status:** Proposed
- **Date:** 2026-12-16
- **Area:** pipelines
- **Related:** ADR-0018 (no car data in the repo), `.github/workflows/release.yml`

## Context

`newhmi/build.sh` linked against libraries copied from the unit's firmware (glibc 2.18, libstdc++ 6.0.19, Qt 5.5.0,
libwayland-client, the vendor's two IVI client libraries). The firmware cannot be in a public repo or on GitHub's
runners, so no CI could build a release. On the unit the HMI must keep running with the firmware's own glibc and
Qt: the Vivante GPU drivers load into our process and need the unit's glibc, and shipping our own Qt costs about
20 MB more on a nearly full partition plus a Wayland platform plugin of our own.

## Decision

Build against files that are not the firmware's, and keep running with the firmware's libraries on the unit.
- The three IVI interfaces we use (`wl_ivi`, `wl_ivi_shell`, `wl_ivi_animation_group`) are defined in our code
  (`tools-src/wl-ivi/wl-ivi-protocol.h`), as wayland-scanner would; no binary links the vendor IVI libraries.
- `scripts/fetch-open-sysroot.sh` builds the sysroot from pinned Ubuntu 16.04 packages (SHA-256 in
  `scripts/open-sysroot.txt`, checked against the signed archive index): real glibc 2.23, libgcc_s and libstdc++
  (their symbol versions matter), link stubs of Qt 5.5.1 and libwayland-client (`tools-src/linkstub/mkstub.py`:
  names, kinds and object sizes, no code, no symbol versions, as the unit's unversioned libraries), the Qt 5.5.1
  headers with our `newhmi/qconfig.h`, and moc.
- Guards: `build.sh` fails on any glibc or libstdc++ symbol version newer than the unit's; on the laptop
  `scripts/check-firmware-symbols.py` checks every symbol the binary takes and every copied object's size against the
  firmware.

## Alternatives considered

- Self-hosted runner on the laptop with the firmware: releases only while the laptop runs, and a runner on a public
  repo is a risk.
- Ship our own Qt (and glibc) on the unit: glibc cannot be ours next to the vendor GPU drivers; our own Qt needs its
  own Wayland platform plugin, ~20 MB per copy on `/Data/mnt-wt` and a slower start. Possible later.
- Link against Ubuntu's Qt libraries directly: the binary would ask for symbol version `Qt_5`, which the unit's Qt
  does not have (the loader accepts that, but the binary would differ from today's for no gain).
- Build Qt 5.5 and glibc 2.18 from source in CI: hours per build and old glibc does not build with today's compilers.

## Consequences

- Any machine with Ubuntu's cross g++ builds the HMI; CI makes a release on every push to `main`.
- A symbol that Ubuntu's Qt 5.5.1 exports but the unit's 5.5.0 lacks would link and fail on the unit:
  `check-firmware-symbols.py` catches it, but only where the firmware is (not on CI).
- Moved as well (2026-12-16): nachmi-aa (stubs of EGL with wl_egl_*, GLES2, libasound, and libvpu from a list of
  the functions libimxvpuapi calls), dropbear, sftp-server, dbuslog, sigsweep (libdbus stub). Their code is the same
  as from the firmware sysroot (dropbear and sftp-server byte-identical; the same imports everywhere). nachmi-aa no
  longer needs NXP's VPU headers either: `tools-src/nachmi-aa/vpu-abi` declares the decoder part of the unit's
  libvpu.so.4 from the library itself (PROVENANCE.md there), libimxvpuapi is built without its encoder. Only qmlrun (a
  development tool) still builds against the firmware.

## Where to look

`scripts/fetch-open-sysroot.sh`, `scripts/open-sysroot.txt`, `tools-src/linkstub/mkstub.py`,
`tools-src/wl-ivi/wl-ivi-protocol.h`, `newhmi/build.sh`, `scripts/check-firmware-symbols.py`,
`scripts/release-pack.sh`, `.github/workflows/release.yml`.
