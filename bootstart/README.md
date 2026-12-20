# bootstart: our HMI as the default at boot (early start)

Work in progress, kept apart from the current install (`scripts/unit/nachmi.cmd`, `scripts/stick-push.sh`,
`newhmi/`), which is unchanged. Decision: ADR-0017.

## Goal

At power-on our HMI comes up and the vendor HMI never starts. The vendor HMI stays installed and comes back
when ours fails, when the owner taps Restore, or when autostart is turned off.

## How it works (phase 2 built; installed by phase 3)

- `unit/nachmi-gate.service` runs `gate.sh` (oneshot, 5 s limit, after the `/Data/mnt-wt` mount at ~3.5 s, before
  every vendor HMI unit). It creates `/run/nachmi/takeover` when `/Data/mnt-wt/nachmi/autostart` exists, the installed
  HMI is complete (`MD5SUMS`, `nachmi-hmi`, `qml/main.qml` there) and the bad-boot count is below 2 (it counts up;
  `run.sh` sets it to 0 once our HMI has shown its window and run for a minute). With `current/aa/nachmi-aa` installed
  also `/run/nachmi/own-aa`. Each decision is a line in `/Data/mnt-wt/nachmi/logs/gate.log`. The whole boot waits for
  the gate (`oip-cpi-mandatory.target` wants it; the vendor's focussed phase trigger waits for that target), so it
  only touches tiny files: an `md5sum` of the whole HMI there stalled the boot by 25 s on the car (visit B,
  2026-11-03). `run.sh` checks the MD5 on its RAM copy before starting our HMI (damaged: vendor HMI).
- `unit/dropin-vendor.conf`, installed as `<unit>.d/nachmi.conf` on the 30 vendor HMI units `vendor-units.sh` lists
  (every Wayland client, as `nachmi.cmd` stops them, plus SurfaceManager): `After=nachmi-gate.service`,
  `ConditionPathExists=!/run/nachmi/takeover`. With the flag systemd skips them (a skipped condition is no failure, so
  `recovery@` does not fire); without it the vendor boots as always. `unit/dropin-aa.conf` on the Android Auto daemon
  uses `own-aa` instead (it serves our HMI unless nachmi-aa replaces it). The vendor's own
  `/run/prohibit_service_start` is no option: it stops 197 units, `dbus` among them.
- The staged boot gets no drop-in: besides the apps (skipped one by one) it starts `iptables`, the dynamic firewall
  and `fullUserMode`.
- `unit/nachmi.service` runs `run.sh` right after the compositor (`WantedBy=focussed.target`, in the master's place):
  copies `current/` to `/tmp/nachmi-boot`, reads the settings from `conf/` (same files as `nachmi/` on the stick),
  starts nachmi-aa if installed, then our HMI with `NACHMI_BOOT=1`.
  - After our first frame it writes `/tmp/uifwk.internalapp.runup_complete`, which the vendor internal app writes
    when it is up: its path unit lets the LUC manager go on with the boot (staged boot, `fullUserMode`,
    `unfocussed.target` with the projection daemons). Without it a backup timer does that only at 50 s.
  - Restore (back to the vendor HMI for this drive): "Restore factory HMI" (exit 0 after the first frame), or the
    third crash (two restarts; no window within 60 s counts as a crash). It removes the flags, starts SurfaceManager,
    the core, the other wanted vendor HMI units and the staged boot.
  - Power-off (SIGTERM): no restore. Logs: `/tmp/nachmi-boot/`, at the end and every 30 s while it runs `/mnt/mmc_ovip_rw/nachmi/logs/run-<n>/` on the eMMC (`/Data/mnt-wt/nachmi/logs/` without the eMMC; `gate.log` stays on /Data).
    Kept (owner, 2026-11-13: nothing else stays on the car; 20 since 2026-11-16, was 5): the last 20 drives (boots with the car on; the file `drive`
    holds "<start> <length>") and this boot's folder, 150 MB in all; the oldest goes first, this boot's never. A boot
    without a drive is removed by the next boot; the runs left on /Data from before the eMMC are removed at start. On the eMMC the HMI and nachmi-aa outputs
    are saved whole (one output over 14 MB keeps its first 1 MB and last 8 MB); on /Data cut (first 1500 and last 3000
    lines, 20 MB in all). Our HMI lists them: System settings, About, Drive logs.
    The logs in RAM are cut to their first 256 KB and last 3 MB once over 4 MB (checked every 30 s, as `nachmi.cmd`).
- On the rootfs: only the unit files and drop-ins (a few KB, one remount), and the camera library `nachmi-cam.so`
  next to parkaid's drop-in (ADR-0021: parkaid starts before `/Data/mnt-wt` is mounted). Everything else on
  `/Data/mnt-wt`.
- Camera library (ADR-0021, `tools-src/nachmi-cam`; idea from nac_unchained by Omelnyk55): `gate.sh` creates
  `/run/nachmi/cam` with the takeover unless `conf/cam-off` (settings file `cam-off` on the stick) or
  `boot/cam-off-auto` exists; only then does the library change parkaid's camera texture (smooth instead of blocky)
  and let parkaid draw at the size our HMI shows it (1680x810 instead of 1344x648).
  `run.sh` removes the flag on restore, and every 10 s counts parkaid's starts in the journal: more than one, and the
  flag goes at once and `boot/cam-off-auto` keeps it off until the next install. Its log: `nachmi-cam.log` in the run
  logs.
- systemd on the unit is **204**: drop-ins, `RequiresMountsFor=` and `systemd-analyze critical-chain` exist.
- Hang check: with `NACHMI_HEARTBEAT` our HMI writes a growing number every 5 s from its GUI thread; `run.sh` stops
  it when the number has not changed for 20 s (frozen) and counts that as a crash. Checked only once a beat has come,
  so an older build without the heartbeat (after a rollback) is not stopped for it.

## Phases

| | What | State |
|---|---|---|
| 0 | Boot capture: what the vendor HMI does only at boot, and the unit timings | done: 2 captures (`notes/boot-capture-2026-11-01.md`); `nachmi-bootcap.service` is still installed (inactive, count 0) |
| 1 | Our HMI takes over those boot-only jobs, only with `NACHMI_BOOT` | built, not on the car: NSM session, Android Auto (14 calls), CarPlay (6 calls + client properties, activation), AVC. Not done: NSM shutdown client, LUC session |
| 2 | Gate, drop-ins, `nachmi.service`, runner (`nachmi.cmd` left as it is; settings read in both) | built, dry run passes; not installed |
| 3 | Install / on / off / rollback / uninstall / logs scripts; `nachmi.cmd` refuses while our HMI runs from the boot start | built, dry run passes; not on the car |
| 4 | Safety: bad-boot count, crash limit, hang check (heartbeat) | built, dry run passes. Deferred: a Settings switch "Start nachmi at boot" (new UI, design system first; `nachmi-on/off.cmd` do it) |
| 5 | Logs without a stick: `logs/run-<n>`, `logs/gate.log`, `nachmi-logs.cmd` | built |
| 6 | Car test, one visit at a time (checklist below) | next |

## Phase 0: boot capture

Changes nothing on the car apart from one unit file: the vendor HMI boots as always and is recorded.

| File | Runs | Does |
|---|---|---|
| `unit/nachmi-bootcap.service` | at every boot, after `dbus.service` and the `/Data/mnt-wt` mount | starts `bootcap.sh` |
| `bootcap.sh` | from `/Data/mnt-wt/nachmi/boot/` | while `capture-left` > 0: counts it down, logs the system bus 180 s (`dbuslog`), then `systemd-analyze` (time, blame, critical-chain, plot), every unit's start times, NSM session states, `ps`, mounts, dmesg; keeps the last 5 in `/Data/mnt-wt/nachmi/logs/boot-<n>/` |
| `bootcap-install.cmd` | from the stick | copies the script and `dbuslog`, arms 3 boots (`nachmi-boot/boots`), writes the unit (remount rw, then ro; skipped when unchanged) |
| `bootcap-collect.cmd` | from the stick | moves the captures to `BOOTCAP/` on the stick (MD5-checked before deleting on the unit) |
| `bootcap-uninstall.cmd` | from the stick | removes the unit and `boot/`; keeps `logs/` and `ssh/` |

Steps:

1. `bootstart/stick-push.sh bootcap-install` (`DRIVE=D:` for the second stick), stick in the car, wait for the log
   `BOOTCAP-INSTALL.log` (`=== done`).
2. Stick out. Switch the car off, wait until the NAC is down, switch on. Leave the stick out for 3 minutes.
   Do this 2 or 3 times (each cold boot uses one capture).
3. `bootstart/stick-push.sh bootcap-collect`, stick in, then `scripts/stick-collect.sh bootcap`.
4. Later (or when phase 2 replaces it): `bootstart/stick-push.sh bootcap-uninstall`.

What the captures answer:
- Every D-Bus call the vendor HMI makes at boot that our HMI does not yet make (phase 1's list).
- When `/Data/mnt-wt` is mounted against when `ovip-sys-hmi-uifwkmasterprocess` starts: whether the gate (which
  reads `/Data/mnt-wt`) can sit before the HMI without delaying it.
- Time from power-on to the compositor, to the vendor HMI, to parkaid: the target for our first frame.

## Phase 1: the vendor HMI's boot-only jobs in our HMI

`newhmi/src/projection/VendorBootConfig.*` holds the captured set-up (this car's values). It is sent only with
`NACHMI_BOOT`, so stick runs are unchanged. Types come from the vendor apps' own QtDBus marshalling helpers
(disassembled), not from the daemons' introspection: AAPService's session configuration is `(bbbbbuu)`, not `(bbbbbu)`.

- `VendorAndroidAuto::activate`: the 14 Configuration calls, then our video set-up and activation as before.
- `VendorCarPlay::daemonUp`: audio formats, latencies, buffer, keys, audio devices, video layers; then as before;
  `wideScreen` sends the vendor's client properties (display widened to 1632x720) and activates once more.
- `PowerState::start`: `RegisterSession("HmiSessionState","HmiLc",1,1)` before the first `SetSessionState`.

- Sound: the vendor audio app's boot calls mostly repeat what the core audio adapter (kept running) restored ~1.7 s
  earlier (speed-dependent volume 33, user profile 1) or what the AudioManager already has (volume); only AVC (sink 1
  property 26) comes from the app alone, so `main.cpp` sends AVC on in boot mode (`sendAudioBootConfig`). Radio (34,
  35) and Android Auto (36, 17) properties are sent by our HMI anyway.

Not done: the NSM shutdown client (without one the NSM does not wait for us at power-off), `ForegroundLUCRegisterSession`.

Check: `bootstart/test/hmi-check.sh` (about 3 min): laptop build in a temp dir, self-check of every call's signature,
then against the car emulator (fake daemons with the vendor's signatures): all calls arrive in boot mode, none from
the stick. `KEEP_HMI=<path>` keeps the build, e.g. for `newhmi/test/aa-check.sh` (passes).

## Phase 3: install and the stick scripts

`bootstart/stick-push.sh <action>` puts the script of that name on the stick (`DRIVE=D:` for the second stick).
Every script writes a log on the stick, blinks 5 times when done and 2 slow times when it failed.

| Script | Does |
|---|---|
| `nachmi-install.cmd` | `stick-push.sh nachmi-install` first runs `scripts/stick-push.sh` (build, logs archived, `nachmi/` with the HMI and the settings files), takes `nachmi.persistent.cmd` off the stick, adds `nachmi-boot/`. On the unit: the HMI to `current/` (MD5-checked against the stick; the old one to `previous/`), settings to `conf/`, scripts to `boot/`, bad-boot count 0; units and the 36 drop-ins to the rootfs (remount only when something differs). Autostart from `AUTOSTART=on` (default off: installed, inactive). Effective from the next boot. |
| `scripts/ssh-install.sh` | the same install over SSH (root): builds, sends the stick's layout as a `tar` stream to `/tmp/nachmi-ssh`, keeps the unit's `conf/` unless `SETTINGS=<folder>`, runs `nachmi-install.cmd` there and prints its log. `AUTOSTART=on`, `AA=on` as on the stick. Check: `bash bootstart/test/ssh-install-check.sh` (firmware chroot, about 15 s). |
| `nachmi-on.cmd` | autostart on, bad-boot count 0 |
| `nachmi-off.cmd` | autostart off; if our HMI runs from the boot start, the vendor HMI comes back at once. The glovebox stick. |
| `nachmi-rollback.cmd` | swaps `current/` and `previous/` |
| `nachmi-uninstall.cmd` | units and drop-ins off the rootfs, `boot/ current/ previous/ conf/ autostart` gone; `logs/` and `ssh/` kept; vendor HMI at once if ours runs |
| `nachmi-logs.cmd` | to `NACHMI-BOOT/` on the stick (one already there becomes `NACHMI-BOOT-<n>`): state (flags, count, MD5, units, drop-ins, key units active?), this boot's run and HMI output, kept runs, gate log, boot plot. Then everything log-like is cleared from the unit, each item only when it is on the stick with the same files and bytes: the run folders (not the running boot's), boot captures, sweep logs (not of a running sweep), and the loader's log is emptied. `gate.log` stays (the gate keeps its last 20 lines). Works with the vendor HMI running or nachmi uninstalled too. Also the HMI's "Save to USB" and, with a head, `scripts/unit/grab.persistent.cmd` (every insertion) |

`scripts/unit/nachmi.cmd` refuses to start while `/run/nachmi/takeover` exists (a second HMI would fight ours).

## Phase 6: car test checklist

One visit at a time; each ends with the logs on the laptop (`scripts/stick-collect.sh <name>`) and a look at them
before the next. Two sticks: **F:** for the scripts, **D:** as the glovebox stick with only
`nachmi-off.persistent.cmd` (`DRIVE=D: bootstart/stick-push.sh nachmi-off`, then rename `nachmi-off.cmd` on D: to
`nachmi-off.persistent.cmd`: the loader then runs it on every insertion, never renames it to `.done`). Way back at any
point: D: in (vendor HMI at once, from then on). Left in at boot, it runs once the loader starts and restores the
vendor HMI after our HMI's first seconds.

**Visit A: install, still inactive (about 15 min).** Proves the install is clean and the drop-ins do nothing without
the flag.
1. Laptop: settings for the boot HMI onto F: if wanted (`writes`, `media`, ... are in
   `work/stick-backup/2026-11-01-before-bootcap/nachmi/`), then `bootstart/stick-push.sh nachmi-install`.
2. Car: F: in, 5 quick blinks (2 slow = failed, see `NACHMI-INSTALL.log`), F: out.
3. Cold boot (leave the car, or reset), F: out: the vendor HMI exactly as always.
4. Laptop `bootstart/stick-push.sh nachmi-logs`; car F: in, 3 blinks (loader) then 5 (done), out; laptop `scripts/stick-collect.sh boot-a`.
   Pass: `NACHMI-BOOT/state.txt` autostart off, drop-ins 31, `nacap-loader: active`, gate.log "autostart off", no
   new failed units.

**Visit B: the first early start (about 20 min).** D: (off) in the glovebox.
1. Laptop: `AUTOSTART=on bootstart/stick-push.sh nachmi-install` (F:): installs the latest scripts and turns autostart on
   in one go (`nachmi-on` alone only turns it on; the car has visit A's run.sh, without the early restore-request check).
2. Car: F: in, 5 blinks, out. Cold boot.
3. Watch: no vendor HMI at any point; seconds from power-on to our first picture; touch; climate values; reverse
   gear (camera picture); radio/media if `media` is set; after the startup screen plug in the phone (Android Auto or
   CarPlay).
4. Laptop `nachmi-logs` onto F:; car F: in (3 blinks: the loader still runs under our HMI; then 5: done), out; laptop
   `scripts/stick-collect.sh boot-b`. Pass: gate "takeover", run.log "first frame", "runup complete", bad-boot count
   back to 0 after a minute, `oip-pi-androidauto` / `oip-pi-dipo` / `ovip-sys-start-fullUserMode` active.
5. Anything wrong: D: in (vendor HMI at once). Car still fine without the stick afterwards.

**Visit C: the ways back (about 20 min).**
1. Restore button (Home or About, tap twice): the vendor HMI comes back; next cold boot is ours again.
2. D: in while ours runs: the vendor HMI at once; next cold boot the vendor's. Then `nachmi-on` again (F:).
3. Ignition off while ours runs: screen goes dark (`PowerState`, never seen on the car); next visit's `nachmi-logs`
   shows `logs/run-<n>/run.log` ending "stopped (power-off)".

Afterwards, if wanted: `nachmi-rollback` to the earlier HMI, `nachmi-uninstall` to remove it all
(`bootcap-uninstall` removes the phase 0 capture unit, still installed but inactive).

Check: `bash bootstart/test/dryrun.sh` (firmware chroot, ADR-0006; phase 0: 19 checks, phase 2 and 4: 39, phase 3: 26;
about 3 minutes).
