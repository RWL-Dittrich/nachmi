# qmlrun: QML launcher for the unit + GPU benchmark

The firmware ships no `qmlscene`/`qml`, so `tools-src/qmlrun/` is a 15-line
launcher cross-built against the unit's own Qt 5.5.0, glibc 2.18 and libstdc++ 6.0.19.

## One-time setup (work/qt55-src)

```bash
D=~/nachmi/work/qt55-src
# headers: Qt 5.5.1 qtbase + qtdeclarative (md5 checked against download.qt.io md5sums.txt)
curl -fsSLO https://download.qt.io/archive/qt/5.5/5.5.1/submodules/qtbase-opensource-src-5.5.1.tar.xz
curl -fsSLO https://download.qt.io/archive/qt/5.5/5.5.1/submodules/qtdeclarative-opensource-src-5.5.1.tar.xz
# extracted to $D/x; $D/include/Qt{Core,Gui,Network,Qml,DBus}/<header> are one-line forwarders to the sources (QtDBus: lowercase headers only)
# $D/include/QtCore/qconfig.h is hand-written: copy notes/qconfig.h there (vendor build string: arm hardfloat, qreal=double, no namespace)
# $D/sysroot: symlinks to rootfs lib + usr/lib, host crt1.o/crti.o/crtn.o, libc.so linker script
```

Build: `sh tools-src/qmlrun/build.sh` → `work/qmlrun`. The script fails if the binary needs
anything newer than GLIBC_2.18 / GLIBCXX_3.4.19 / CXXABI_1.3.7 (current: GLIBC_2.4, CXXABI_1.3).

Run under qemu (needs `LC_ALL=C`, else the guest glibc asserts on the host locale):

```bash
env -i PATH="$PATH" LC_ALL=C QT_PLUGIN_PATH=$NACHMI_ROOTFS/usr/lib/qt5/plugins \
  QML2_IMPORT_PATH=$NACHMI_ROOTFS/usr/lib/qt5/qml \
  qemu-arm-static -L $NACHMI_ROOTFS work/qmlrun -platform minimal file.qml
```

`-platform offscreen` loads QtQuick QML up to GL context creation (no GPU under qemu).

## Finding: vendor *Api QML plugins are not standalone

`import ClimateApi 1.0` fails outside the vendor UI process:
`libclimateapi.so.1: undefined symbol: _ZN28ClimateRearFunctionBLAdaptor16staticMetaObjectE`.
That symbol lives in `/usr/lib/ovip/Vehicle/ClimateHMILib/libClimateHMILib.so.1.0.0`, which in turn
needs `_ZTI7CGlobal` (UI framework). The vendor process provides these via `QT_PLUGIN_PATH=
/usr/lib/ovip/AppFwk/{Core,Domains}:/usr/lib/ovip/UIFramework`. Using the *Api modules from a new
HMI means loading that framework chain too, or talking D-Bus directly.

## Unit script

`scripts/unit/qmlbench.cmd` (+ `qmlbench/bench.qml`, `qmlbench/qmlrun`): since run 3 it runs next
to the vendor HMI and stops nothing. Three 8 s scenes (list scroll, 200 translucent rects,
24 layer.enabled items), two passes (vsync, `QMLRUN_SWAP_INTERVAL=0`), `RESULT … fps=… worst_frame_ms=…`
lines in `QMLBENCH.log`, plus a read-only health snapshot before/after (HMI MainPIDs, failed units,
`/var/lib/systemd/system_status.txt`, NHM fail counts). Runs 1-2 stopped the HMI units; see below.

## Run 1 (2026-10-28, log: notes/QMLBENCH-run1.log)

- GPU: `Vivante GC2000+`, `OpenGL ES 3.0 V5.0.11.p8.41671`; screen 1920x720; display vsync 20.14 ms (~49.7 Hz).
- Ran at `up 0 min`: boot jobs still queued, so the stop job for `uifwkmasterprocess` was canceled
  ("Job ... canceled", stop rc=1) and the master kept running. Only the app area went dark; the
  benchmark window was not visible.
- All three scenes gave 24.3 fps: a throttle (invisible surface / every second vsync), not GPU load.
- Restore worked (`HMI restored: yes`); restarting `luc-manager` and the app services showed the
  Peugeot splash for ~30 s. systemd printed "Unit file ... changed on disk" for several units;
  the script writes nothing under /etc, cause not investigated.
- Fixes for run 2: wait for `systemctl list-jobs` to be empty, abort if an HMI unit is still active
  after stop, second pass with `QMLRUN_SWAP_INTERVAL=0` for render throughput.

## Run 2 (2026-10-28, log: notes/QMLBENCH-run2.log)

- `up 1 min`, `systemctl list-jobs` empty, but the stop was still undone: master and app process
  came back with new PIDs within 2 s ("Job ... canceled", stop rc=1). Benchmark skipped, restore OK.
- Cause: `ovip-sys-start-unfocussed-staged.service` runs `/lib/systemd/system/cgroups/staged-boot.sh`,
  which `systemctl start`s navapp, radio, media, phone, internet, settings, ... one by one. Those units
  `Requires=ovip-sys-hmi-uifwkmasterprocess.service` (vrarbitrator requires the app process), so each
  start pulls the HMI back. The job queue is empty between stages. LUC events (`cgroups/config/focussed`,
  `event-rvc`, hard keys) also start the master.

## Why the benchmark no longer stops the HMI: vendor recovery

- HMI units have `OnFailure=recovery@%p:N` (master :1, surface manager :2, app process/apps :3).
  `/usr/bin/recovery` appends `RECOVER: ...` to `/var/lib/systemd/system_status.txt`, may wipe
  `/var/lib/fontconfig`, then runs `recovery.exe`.
- `recovery.exe`: named strategies come from `/etc/recovery-service-strategies.conf`
  (`srvRestart`: crash1-3 SRV_RST, crash4 DEL_PERS_APP_DATA + SRV_RST, crash5 DO_NOTHING;
  `sysRestart`: same but crash4 → DEL_PERS_APP_DATA + SYS_RST). Numeric strategies (what the HMI units
  use) go to `libAsyncRecoveryCompat.so` `main_old` (restart unit, delete persistency, node restart).
- Crash count = NodeHealthMonitor `org.genivi.NodeHealthMonitor.Info.ReadAppStatistics(s unit, i n) -> au`
  (fail count per lifecycle, newest first; summed until a lifecycle with 0). NHM persists this
  (`historic_lc_count = 5`), so failures add up across ignition cycles.
- A clean `systemctl stop` (exit 0 or SIGTERM) is not a failure, but a Qt app that exits non-zero or
  crashes on SIGTERM would be. Runs 1-2 did not log whether that happened; run 3 reads the NHM counters
  and `system_status.txt` to check.

## Window visibility: the compositor is IVI-managed (2026-10-29)

- `/etc/wayland/compositor.conf`: `plugin = ivi, viv-output, xkb, screenshooter, notify`, `ivi-shell-gid=10579`.
  `hide-by-default` is a compositor option and is not set there.
- Protocol is XS Embedded's own, not GENIVI. Decoded from the client libs' `wl_interface` tables:
  - `wl_ivi` (libwayland-ivi-client.so.0): `register_surface(o wl_surface, s id)`
  - `wl_ivi_shell` (libwayland-ivi-shell-client.so.1): `create_animation_group(n)`, `set_keyboard_focus(o?s)`,
    `surface_snapshot(ns)`, `observe(nsu)`, `output_snapshot(no)`; events `surface_registered(s)`, `surface_deregistered(s)`
  - `wl_ivi_animation_group`: `start/stop/finish/destroy`, `add_trigger(u)`, `animate_scalar(suuufuu)`, `animate_cubicbezier2d(suuuffffffuu)`
  - `wl_ivi_screenshot`: event `done(huiiiu)`
- Plugin `libwlxs-ivi.so` builds view ids as `prefix:id`, or `<pid>:<resource id>` when no id is given, and
  sends `surface_registered` to shell clients (`libZoneManagement.so`, i.e. SurfaceManager). Only
  ZoneManagement, parkaid and media/projection players speak wl_ivi; the UIFwk processes do not.
- qmlrun now registers its window when `QMLRUN_IVI_ID` is set (tested against WSLg's compositor up to
  the registry roundtrip; `register_surface` itself only runs on the unit).
- **No global C++ constructors:** the link uses the host's `crt1.o` (glibc ≥ 2.34), which hands no init function
  to the unit's glibc 2.18 `__libc_start_main`, so `.init_array` never runs. A global `QList`/`QSet` stays
  unconstructed and crashes on first use (found 2026-10-30 in `newhmi`). Use function-local statics (built
  lazily) or plain data; POD globals are fine.
- Header note: Qt class-style includes (`<QtCore/QEvent>`) are forwarders in work/qt55-src/include generated
  from `class Q..._EXPORT QName {` declarations (forward declarations excluded).

## Takeover script

`scripts/unit/takeover.cmd`: waits for staged boot, `touch /run/prohibit_service_start` (vendor app-shutdown
flag), stops every active unit whose ExecStart has `platform wayland` (vendor recovery's own HMI definition),
runs bench.qml registered as `nachmi` in three passes (SurfaceManager running / stopped / stopped+novsync),
dumps /dev/fb0 before and during the first two passes, then removes the flag and starts everything that was
active before. Logs TOUCH lines, NHM fail-count changes and failed units.

## Takeover run 1 (2026-10-29, log + screens: notes/takeover-run1/)

Screens decoded from /dev/fb0 dumps (1920x1440 = two 1920x720 buffers, BGRX, `pan` alternates) with
`scripts/fb2png.py` (no Pillow in the venv).

- **Our window is shown and gets touch once SurfaceManager is stopped too.** `fb-nosm.png` shows bench.qml
  fullscreen (banner + list scene); 31 TOUCH lines over x 422-1616, y 100-644. Black bands in the dump are
  tearing from reading fb0 while the compositor draws, not on-screen content.
- With SurfaceManager running (`fb-sm.png`) the panel shows only the Peugeot logo; our registered
  surface stays hidden and gets no touch. SurfaceManager decides visibility; unknown ids stay hidden.
- Frame rate is capped at ~24.4 fps (~41 ms = 2 x 20.14 ms vblank) in every pass: hidden or visible,
  vsync on or off (`QMLRUN_SWAP_INTERVAL=0` has no effect), light or heavy scene. qmlrun used 17-42 % CPU,
  the system was ~50 % idle. So the limit is the presentation path, not GPU or CPU; all three scenes fit
  the 41 ms budget. Worst frames 117-159 ms in the `layers` scene (FBO creation on scene start).
- 26 Wayland units stopped in 11 s (3 stop jobs "canceled": connectionmgr-app, navkit, drive-app, all
  ended inactive). `navapp.service` ended **failed** → NHM `navapp.service 0->1` for this lifecycle.
  No recovery ran (flag blocks recovery@; no `RECOVER:` in system_status.txt). Restore: 3 core + 29 other
  units started, `HMI restored: yes`, no failed units. HMI was down 65 s; script total 1 m 45 s.
- Qt reported an exception thrown from an event handler while pass `sm` was quitting (after BENCH_DONE).
- Before the next takeover: stop navapp/navkit cleanly (or log `systemctl status navapp` to see why it
  fails), and do not repeat in consecutive ignition cycles while navapp still fails on stop.

## Why the display runs at ~25 fps

Vendor sets the compositor refresh interval to 2 after every boot. Full write-up with commands:
`notes/display-framerate.md`.
