# AGENTS.md — ~/nachmi (new HMI for the e-208 display)

This workspace is for building a **replacement HMI** for the centre display of the
owner's Peugeot e-208 infotainment unit (NAC). It contains a copy of the vendor
firmware for reference and a full reverse-engineering toolchain for reading it.

Owner's own hardware. Nothing here is used to modify a third-party system.

---

## 1. What the unit is

| Item | Value |
|---|---|
| Device | Peugeot e-208 NAC head unit (Continental/PSA "OVIP" platform) |
| Build | `44.07.33.32_NAC` (firmware package `PSA_ovip-int-firmware-version_44-07-33-32_NAC-r0_NAC_EUR_WAVE4.tar`) |
| CPU / ABI | 32-bit ARMv7, hard-float EABI5 (`Tag_ABI_VFP_args: VFP registers`) |
| SoC (measured) | NXP i.MX6 QuadPlus rev 2.0: 4× Cortex-A9 fixed at 996 MHz, Vivante GC2000+ GPU |
| RAM (measured) | 2 GiB (480 MiB CMA, 384 MiB GPU pool), 1 GiB zram swap |
| Storage (measured) | 1 GiB NAND (UBI; rootfs 83 % full, ~70 MiB free) + 29 GiB eMMC (maps, speech, ~850 MiB rw free). Details: `notes/hardware.md` |
| Kernel | `3.10.53.270d5480c20d4e6177e8a5b65b6e92b5d05fb7b5-rt56`, PREEMPT, built 2023-08-21 |
| libc / C++ | glibc 2.18, libstdc++ 6.0.19 |
| Graphics | Vivante GPU, Wayland compositor (`wayland-viv-compositor`), Qt 5.5 |
| Panel | LVDS, driven by `DispMgrDaemon` (timing, serializer, brightness) |
| Display sizes | several panel variants seen in `usr/share/screens/` (HD / WHD / SD) |
| Storage | UBIFS on NAND (`ubi0_*`); rootfs is mounted read-only at runtime |
| Writable areas | `/var` (ubifs, rw), `/Data/mnt-wt` (ubifs, rw), `/tmp` and `/run` (tmpfs) |

The tree in `original-firmware/` is a complete unpacked root filesystem
(`rootfs/`), plus the delivered package (`swl/`) and the decrypted NAND image
(`decrypted/`). See `original-firmware/README.md` for the walkthrough.

## 2. How the HMI is built in the vendor image

The UI is a set of small **Qt/QML applications on top of a Wayland compositor**,
started by systemd and connected by D-Bus. There is no single monolithic UI
process.

```
kernel → systemd → DisplayConfigurationService ─┐
                   DispMgrDaemon (LVDS panel)   ├→ wayland-viv-compositor
                   ovip-*.service (apps) ───────┘        ↑
                                                         └── Qt 5.5 QML clients
```

Key pieces:

| Piece | Where | Notes |
|---|---|---|
| Display manager | `/usr/bin/DispMgrDaemon` | LVDS2 serializer/deserializer, panel timing, brightness, screen dumps |
| Display config | `/usr/bin/DisplayConfigurationService` | owns the display configuration state |
| Compositor | `/usr/bin/wayland-viv-compositor` | Vivante EGL; Qt clients use `qwayland-egl` |
| App framework core | `/usr/bin/ovip/AppFwk/ApplicationFwkCore` | app lifecycle, service registry |
| App installer | `/usr/bin/ovip/AppFwk/ApplicationInstaller` | registers app bundles |
| Apps | `/usr/bin/ovip/<Category>/<App>` | e.g. `Media/MediaApp`, `Conn/…`, `Android/…`, `Audio/…` |
| App resources | `/usr/share/ovip/<App>/` and `/usr/share/ovip/AppFwk/<Category>/` | XML descriptors, config, assets |
| QML modules | `/usr/lib/qt5/qml/{OVIPWidgets,BaseWidgets,LayerWidget}` | widget library, layer-shell support |
| Rendered screens | `/usr/share/screens/*.fb.lzo` | vendor reference renders per resolution/language |
| Splash | `/usr/share/SplashScreenStatic/` | boot logo |
| Sounds | `/usr/share/soundgen/` | beeps/ring tones |
| Browser | `/usr/bin/WebBrowser`, `/usr/share/brw/` | used for web-ish screens |
| Radio core | `/usr/bin/brsCore` (`brs-amfmcore.service`) | tuner, station lists, presets; owns `com.continental_corporation.DBus.radioservices.*` (`notes/radio-stack.md`) |
| Navigation | `/usr/bin/NavKitApp`, `/usr/share/navkit/` | NavKit |
| Media | `media-player`, `msc-player`, `xslim-player`, `mms` | media pipeline (Cinemo) |
| Vehicle services | `CeaService`, `CeaClients`, `CarInfo`, `TelematicBoxManager` | D-Bus `com.contiautomotive.*` |

### The app pattern

A vendor app is normally four things:

1. a binary under `/usr/bin/ovip/<Category>/`,
2. a resource directory under `/usr/share/ovip/<App>/` (XML descriptor, config,
   images, translations),
3. a systemd unit `ovip-*.service` (see `etc/systemd/system/`), pulled in by
   `unfocussed.target`, and
4. a D-Bus name it registers (`etc/dbus-1/system.d.closed/*.conf` shows the
   namespaces).

Service descriptors are readable XML, e.g.
`/usr/share/ovip/AppFwk/Hmi/HmiAfwkService.xml` and `HMIKeyboardDataService.xml`.
They define the interface an app exposes to the rest of the HMI.

### Display specifics worth knowing

- `DispMgrDaemon` is the only component that should touch LVDS timing,
  serializer registers and backlight; it also exposes brightness/lifecycle state.
- `/usr/share/screens/*.fb.lzo` are lzop-compressed **framebuffer images** for
  the panel variants (`screen0`, `screen0_HD`, `screen0_WHD`, `screen0_sd_cn_el`,
  …). Use them as the reference for layout, safe areas and status-bar geometry.
- `wayland-viv-compositor` expects Qt Wayland clients; the Qt platform plugin is
  `qwayland-egl` (`QT_QPA_PLATFORM=wayland`).

## 3. Toolchain in this workspace

`source ~/nachmi/env.sh` first. It exports:

| Variable | Value |
|---|---|
| `NACHMI` | `~/nachmi` |
| `NACHMI_FW` | `$NACHMI/original-firmware` |
| `NACHMI_ROOTFS` | `$NACHMI_FW/rootfs` (the tree to read) |
| `NACHMI_SWL` | `$NACHMI_FW/swl` |
| `NACHMI_DECRYPTED` | `$NACHMI_FW/decrypted` |
| `JAVA_HOME`, `GHIDRA_INSTALL_DIR` | Ghidra 12.2 + JDK 25 (shared install under `~/nacrce/tools`) |
| `PATH` | `~/nachmi/bin` (launchers for the tools in `~/nacrce`, workspace only, not in git) then the shared Python venv |

Tools:

| Command | Purpose |
|---|---|
| `ghidra-re analyze BIN` | import + auto-analyse, cache under `~/nachmi/work/` |
| `ghidra-re info/list/strings/decompile/xrefs/search` | query the cached analysis |
| `ghidra` / `ghidra-headless` | GUI / headless Ghidra |
| `run-arm BIN [args]` | run an ARM binary from `$NACHMI_ROOTFS` under qemu-user |
| `qemu-arm-static -L "$NACHMI_ROOTFS" BIN` | same, manually |
| `gdb-arm` | gdb-multiarch + GEF, attach to `qemu -g 1234` |
| `capa`, `floss`, `upx`, `unblob`, `yara` | capability/strings/unpack/extract helpers |
| `python3` | shared venv: pyghidra, capstone, unicorn, pwntools, LIEF, angr |

Ghidra projects and exports live in `~/nachmi/work/projects` and
`~/nachmi/work/exports` (the helper resolves them from its own location, so do
not move `scripts/ghidra_re.py`).

## 4. How to explore the firmware

Quick recipes (see `original-firmware/README.md` for the full walkthrough):

```bash
source ~/nachmi/env.sh
ls "$NACHMI_ROOTFS/usr/bin/ovip"
sed -n 1,40p "$NACHMI_ROOTFS/etc/systemd/system/ovip-core-ssw-display-manager.service"
cat "$NACHMI_ROOTFS/usr/share/ovip/AppFwk/Hmi/HmiAfwkService.xml"
ghidra-re analyze "$NACHMI_ROOTFS/usr/bin/DispMgrDaemon"
ghidra-re strings "$NACHMI_ROOTFS/usr/bin/DispMgrDaemon" --filter 'LVDS|brightness'
ghidra-re decompile "$NACHMI_ROOTFS/usr/bin/DispMgrDaemon" --func main
```

Rules of thumb:

- Prefer `$NACHMI_ROOTFS` (complete tree) over any other copy.
- Read systemd units and D-Bus policy files before binaries: they explain who
  starts what and who talks to whom.
- Strings and XML in `usr/share/ovip` are the cheapest source of UI structure,
  labels, translations and service names.
- Binaries are stripped; `ghidra-re` gives you function boundaries, xrefs and
  decompiled C. Qt meta-object names (`Q_...`, `qt_...`) are often still in the
  binary and are very searchable.
- `usr/share/screens` shows the *vendor's* final look; treat it as the reference
  for the new HMI's layout and metrics.

## 5. Running scripts on the unit

The unit runs a small development helper service that executes scripts from a USB
stick as root. That is the normal way to run anything on it (no rebuild, no
display interaction):

- drop `<name>.cmd` in the root of a FAT32 stick labelled `NACMEDIA`
- insert it; `nacap-loader.service` picks it up within ~3 s, blinks 3×, runs it
  with `sh`, renames it `<name>.done`, and appends output to
  `/var/nacap/loader.log` (on the unit)
- `$1` is the stick mount point — always use it instead of a hard-coded name
- scripts run as root; the stick itself is mounted `ro,noexec`

**Read [`how-to-interact-with-unit.md`](how-to-interact-with-unit.md) before
writing a unit script** — it has the template, the BusyBox applet list, the
writable paths (`/var`, `/Data/mnt-wt`, `/tmp`), the "don't pull while it runs"
rule, and the troubleshooting table.

Scripts kept in this repo live in `scripts/unit/` with a matching `.cmd` name.

## 6. Working on the replacement HMI

Suggested order:

1. **Characterise the display**: panel resolution(s) from `DispMgrDaemon` strings
   and the `usr/share/screens` variants; decide the target layout.
2. **Prototype on the PC**: a plain Qt 5.5 Quick application is enough to iterate;
   QML modules in `usr/lib/qt5/qml` can be loaded directly for look-and-feel.
3. **Decide the integration level**:
   - *standalone*: one QML app on the Wayland compositor, no vendor services;
   - *integrated*: reuse `OVIPWidgets`, register a D-Bus service like the vendor
     apps, and start from a unit next to the existing `ovip-*.service` files.
4. **Reuse the vendor's plumbing where it helps**: display config and brightness
   belong to `DispMgrDaemon`; media/vehicle data are available over D-Bus.
5. **Package it like a vendor app**: binary + resource directory + unit, so it can
   sit alongside the original UI and be switched between them.

The unit is available for testing: the owner can place builds on a USB stick and
start them from the unit's development console. Keep a known-good copy of the
vendor HMI and a way back to it before changing anything that runs at boot.

## 7. Conventions

- Target paths are absolute inside `rootfs/`; always run ARM binaries with
  `-L "$NACHMI_ROOTFS"`.
- The tree is not a git repository. Copy files before bulk edits.
- `rootfs/opt/` is emulator scaffolding (`swgl`, `inject.so`, helper scripts) and
  not part of the vendor image — ignore it unless you are using software GL.
- Document findings in `notes/` (create it) with the file path and the command
  that produced the evidence.
- Every push to `main` is a release: first replace the bullets in `CHANGELOG.md` with what this push changes for
  users. It holds only the changes since the last release and becomes the release description.
- Qt 5.5: avoid Qt 6 APIs and QML syntax; test on the real panel early because
  GPU/EGL behaviour differs from desktop Qt.
