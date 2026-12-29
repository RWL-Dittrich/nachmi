<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/logo/mia-nac-edition-transparent.svg">
    <img src="docs/logo/mia-nac-edition-light.svg" alt="MIA, NAC edition" width="380">
  </picture>
</p>

# MIA

Modern Interface for Automotive, formerly called nachmi. The repo, commands and file paths still use the old name.

> **Work in progress.** nachmi is still very much a work in progress. It has only been tested on one car, a 2020
> Peugeot e-208, and on nothing else. Other models, model years or firmware versions may not work, or may behave
> differently.

```
* Disclaimer
* I am not responsible for bricked head units, black screens on the motorway,
* a climate stuck at 28 degrees in July, dead USB sticks, voided warranties,
* awkward talks with your dealer or insurer, thermonuclear war, or you
* missing your exit because the screen was rebooting. This software
* replaces the screen that shows your reversing camera and controls your
* demisting. Please do some research before you put any of this on your
* own car, and keep the way back to the vendor HMI working. YOU are
* choosing to make these modifications, and if you blame me in any way
* for what happens to your car, I will laugh at you.
* No warranty of any kind (see LICENSE). Not affiliated with Peugeot,
* Stellantis or Continental.
* BEEP! goes the park sensor
```

> **Set it up with an AI coding agent.** This project was built with one, and it is written to be worked on by one:
> `AGENTS.md` and `CLAUDE.md` describe the unit, the build, the install and the way back. Open the repo in an agent
> such as [Claude Code](https://claude.com/claude-code) or [OpenCode](https://opencode.ai) and ask it to get nachmi onto your car. It can check your
> firmware version, build or pick a release, prepare the USB stick or the SSH install (see
> [Install on the unit](#install-on-the-unit)), and read the logs the unit writes back. It cannot see your car: you
> plug in the stick or run the SSH command, and you decide each step. Keep the way back to the vendor HMI working.

A replacement HMI for the centre display of a Peugeot e-208 (NAC head unit, firmware 44.07.33.32): one Qt 5.5 QML
app that runs on the unit next to the vendor's services, with the vendor HMI kept as a fallback. Made for the
owner's own car. Not affiliated with Peugeot, Stellantis or Continental.

![Home: range, climate and the main screens](docs/screenshots/home.png)

## What it does

- **Climate** on both side columns of every screen, the full climate page one tap away.
- **Media:** FM, DAB+ with favourites, USB, Bluetooth, and Android Auto or CarPlay as sources.
- **Android Auto** through our own process (`tools-src/nachmi-aa`: 1080p, decoded on the unit's VPU) in place of the
  vendor's, and **CarPlay** through the vendor's daemon, both inside our HMI. With Android Auto the phone's map and
  turns also go to the instrument cluster (ADR-0022; idea from nac_unchained, see Credits).
- **Phone:** the connected phone, favourites, contacts and calls over Bluetooth.
- **Car settings:** lighting, locking, driving aids, parking, speed and signs, delayed charging.
- **Performance:** 0-50, 0-100, 80-120, quarter and half mile, a g-force meter, and a launch effect.
- **Energy:** consumption of this trip, per 10 km and per trip, and the range.
- **Reverse camera:** the vendor's camera picture with the park sensor zones drawn over it, smoothed by our own
  library in the vendor's camera program (ADR-0021; idea from nac_unchained, see Credits).
- **Developer settings:** SSH, the car's hotspot, a 60 Hz panel.
- **The way back:** "Restore factory HMI" on Home, and the vendor HMI starts again by itself after a bad boot.

The pictures come from the laptop build against the car emulator (`scripts/ds-shot.sh`), so every value in them is
made up.

| | |
|---|---|
| ![Climate](docs/screenshots/climate.png) | ![Media: DAB+ with favourites](docs/screenshots/media.png) |
| ![Phone](docs/screenshots/phone.png) | ![Car settings](docs/screenshots/car.png) |
| ![Performance: a launch, timed](docs/screenshots/performance.png) | ![Settings](docs/screenshots/settings.png) |

| Folder | What |
|---|---|
| `newhmi/` | the HMI (C++ and QML), its checks and build scripts. Start with `newhmi/README.md`. |
| `bootstart/` | starts the HMI at boot instead of the vendor HMI, with the way back |
| `tools-src/nachmi-aa/` | our Android Auto process (aasdk + parts of openauto, GPLv3) |
| `aasdk/` | submodule: our fork of aasdk (github.com/RWL-Dittrich/aasdk, branch `nachmi`), Android Auto protocol |
| `libimxvpuapi/` | submodule: our fork of libimxvpuapi (github.com/RWL-Dittrich/libimxvpuapi, branch `nachmi`), VPU decoding |
| `tools-src/car-emulator/` | the vendor services faked on the laptop, for the checks |
| `tools-src/` (rest) | small tools for the unit: dbuslog, sigsweep, qmlrun, dropbear and sftp-server builds |
| `scripts/link-workspace.sh` | makes the links from the workspace to this repo (see Build) |
| `openauto/cross/` | cross-build of aasdk and its dependencies for the unit |
| `scripts/` | stick scripts for the unit (`scripts/unit/*.cmd`), stick push and collect, reverse-engineering helpers |
| `docs/decisions/` | the decisions (ADRs) |

## What a clone does not contain

The repo holds our own source only. The HMI for the unit needs none of the rows below: `newhmi/build.sh` builds
it against the open sysroot (`scripts/fetch-open-sysroot.sh`, pinned Ubuntu 16.04 packages, fetched on its first
run). The rest needs:

| Needed | Why it is not here | How to get it |
|---|---|---|
| The unit's root filesystem in `original-firmware/rootfs` | vendor firmware | unpack your own unit's firmware there (nachmi-aa, the unit tools, the dry runs, `scripts/check-firmware-symbols.py`) |
| Qt 5.5.1 for the laptop in `work/qt55-host` | built, 2 GB | `notes/qt55-host-build.md` |
| The cross sysroot and Qt headers in `work/qt55-src` (nachmi-aa, qmlrun) | links into the firmware | `notes/qmlrun-build.md` |
| OpenSSL, libusb, Boost, protobuf for the unit | downloads | `sh openauto/cross/build-deps.sh` |

No data from the car is in the repo (ADR-0018): logs, recordings and working notes stay in the workspace, outside it.

## Layout and build

`~/nachmi` is the workspace: `work/`, `original-firmware/` and your own notes live there, outside git. This repo sits
in `~/nachmi/git/nachmi`, and links in `~/nachmi` lead to its folders, so the scripts and docs use paths like
`~/nachmi/newhmi` and `~/nachmi/work`. Our forks of aasdk and libimxvpuapi are submodules (branch `nachmi`, their
`NACHMI.md` lists our changes) in `tools-src/nachmi-aa/`.

```
~/nachmi/
├── git/
│   └── nachmi/          this repo, with aasdk/ and libimxvpuapi/ as submodules
├── work/                Qt builds, downloads, logs (not in git)
├── original-firmware/   the unit's firmware (not in git)
└── newhmi, scripts, ... links into git/nachmi
```

```sh
mkdir -p ~/nachmi/git && cd ~/nachmi/git
git clone --recursive <url of nachmi>     # or later: git submodule update --init
sh nachmi/scripts/link-workspace.sh
cd ~/nachmi && source env.sh
```

The commands below run from `~/nachmi`.

Laptop packages (Ubuntu 24.04): `g++-13-arm-linux-gnueabihf qemu-user-static cmake ninja-build protobuf-compiler
libdbus-1-dev python3-dbus python3-gi dbus-x11 rsync curl`, plus those in `notes/qt55-host-build.md`.

1. Laptop build and checks: `sh newhmi/build-host.sh && sh newhmi/test/checks.sh`
2. Unit tools: `sh tools-src/dbuslog/build.sh`, and the same for `sigsweep`, `dropbear`, `sftp-server`
3. Android Auto: `sh openauto/cross/build-deps.sh && sh openauto/cross/build-aasdk.sh && sh tools-src/nachmi-aa/build.sh`
4. HMI for the unit: `sh newhmi/build.sh` (no firmware needed), then, with the firmware there,
   `python3 scripts/check-firmware-symbols.py newhmi/build/nachmi-hmi`: every symbol it needs is in the unit's libraries
5. Onto a USB stick: `scripts/stick-push.sh <name>` (see `how-to-interact-with-unit.md`)

`env.sh` and `bin/` also point at a Ghidra and Python tool set in `~/nacrce`; that is only for reading the vendor
firmware and not needed to build.

## Releases

Every push to `main` makes a GitHub release (`.github/workflows/release.yml`): `nachmi-<date>-<commit>.zip` from
`scripts/release-pack.sh`, with the files for a USB stick, `ssh-install.sh` and `INSTALL.txt`: the HMI, the boot
scripts, dropbear, sftp-server, dbuslog, sigsweep, and our own Android Auto (nachmi-aa) aside in `extras/aa`.
Everything builds against the open sysroot, no firmware file, and nothing from NXP: nachmi-aa's VPU calls use our own
declarations of the unit's `libvpu.so.4` (`tools-src/nachmi-aa/vpu-abi`, with where each value comes from). CI
cannot run the laptop checks or the firmware symbol check: run both before you push.

## Root access on the unit

Everything below needs a **root shell on the unit over SSH**. A standard NAC does not have that; you open it up
first. If your unit is not already rooted, [open-my-nac](https://github.com/ludwig-v/open-my-nac) (by ludwig-v,
GPL-2.0, building on jcmfernandes' `psa-nac-usbserial-overflow`; not part of this project and not affiliated with
Stellantis/Peugeot) does it without opening the dashboard:

- You flash a cheap ESP32-S3 board (16 MB flash, e.g. a DevKitC-1 N16R8) once from a PC, with a **data** USB cable
  (a charge-only cable is the usual failure). Follow open-my-nac's own README for the flashing; don't guess the
  commands.
- Plug the flashed board into a USB port of the car. Its Wi-Fi `OPEN-MY-NAC` (password `openmynac`) appears after
  ~10 s; join it once from the head unit's own Wi-Fi settings and the board roots the unit by itself (the status
  page is at `http://192.168.4.1`).
- Afterwards the NAC **serves SSH on port 22 as root with no password**. Connect either from a device on the board's
  Wi-Fi with `ssh root@<the IP the status page shows>`, or join the NAC to your own Wi-Fi from the head unit
  settings and reach it there.

> **Set a root password right away** (`passwd` over that SSH session), or anyone on the network has root on your car.
> open-my-nac's README covers locking it down (key-only login). Read its warnings first: it is an unofficial tool,
> "your vehicle, your responsibility", and you must never touch the signed bootloader or kernel.

`<unit address>` in the commands below is that SSH address.

## Install on the unit

Every way below runs the same `bootstart/nachmi-install.cmd`. It puts the HMI in `/Data/mnt-wt/nachmi/current/` (the
one before stays in `previous/`), adds two systemd units and a drop-in on each vendor HMI unit, and takes effect at
the next boot. The vendor HMI stays installed: with autostart off, or after the safety checks in `bootstart/README.md`,
it boots as before. That is why each way installs twice: first with autostart off, to check that all is well, then
with autostart on.

### The easiest way: a release, a USB stick and SSH

You need root SSH access to the unit (see [Root access](#root-access-on-the-unit) above) and a FAT32 USB stick.

**Step 1. Download a release.** Download the newest `nachmi-<date>-<commit>.zip` from the
[releases](https://github.com/RWL-Dittrich/nachmi/releases/latest) and unzip it.

**Step 2. Fill the stick.** Copy everything inside the unzipped `nachmi-<date>-<commit>/` folder to the top of the
stick: `nachmi/`, `nachmi-boot/`, `nachmi-install.cmd` (`extras/` may come along). For our own Android Auto in place
of the vendor's daemon, also copy `extras/aa` to `nachmi/aa` on the stick.

**Step 3. Put the stick in the car** with the unit on.

**Step 4. Log in to the unit:**

```sh
ssh root@<unit address>
```

**Step 5. Find the stick.** It is mounted read-only; the install remounts it to write its log. If this prints
`stick:` with nothing after it, the unit does not see the stick.

```sh
M=$(for m in $(awk '$3 == "vfat" {print $2}' /proc/mounts); do [ -f "$m/nachmi-install.cmd" ] && echo "$m"; done | head -n 1); echo "stick: $M"
```

**Step 6. Install, with autostart still off:**

```sh
sh "$M/nachmi-install.cmd" "$M"; tail -n 5 "$M/NACHMI-INSTALL.log"
```

The log ends with `=== done`; the screen blinks 5 times when done, 2 slow blinks when it failed (the log says why).
Autostart is off, so nothing changes yet.

**Step 7. Check that the vendor HMI still starts.** Switch the car off, wait until the screen is dark, switch it on:
the vendor HMI starts as before.

**Step 8. Turn our HMI on.** Log in and find the stick again (steps 4 and 5: the restart ended the session), then:

```sh
mount -o remount,rw "$M"; echo on >"$M/nachmi-boot/autostart"; sh "$M/nachmi-install.cmd" "$M"; tail -n 3 "$M/NACHMI-INSTALL.log"
```

**Step 9. Start it.** Switch the car off, wait until the screen is dark, and switch it on again: our HMI starts.

**To update later**, do the same steps with the new release. The install takes the settings files from the stick's
`nachmi/` (a release has none: the defaults); to keep the ones on the unit, copy them onto the stick before step 6:
`mount -o remount,rw "$M"; cp /Data/mnt-wt/nachmi/conf/* "$M/nachmi/" 2>/dev/null`.

If you have put the custom script loader `nacap-loader` on your unit (it is not part of the vendor firmware; see
`how-to-interact-with-unit.md`), it runs `nachmi-install.cmd` by itself when the stick
goes in (it blinks 3 times, then 5) and renames it to `nachmi-install.done`; then only read `NACHMI-INSTALL.log`.

To go back: `nachmi-off`, see [Going back and reading the logs](#going-back-and-reading-the-logs).

### Over SSH from a computer

From a release folder or from the source, without a stick. From a release, run `./ssh-install.sh` in the unpacked
folder in place of `scripts/ssh-install.sh`.

**Step 1. Install, with autostart still off:**

```sh
scripts/ssh-install.sh root@<unit address>
```

It prints the install log; it ends with `=== done`.

**Step 2. Check that the vendor HMI still starts.** Switch the car off, wait until the screen is dark, switch it on.

**Step 3. Install again with autostart on:**

```sh
AUTOSTART=on scripts/ssh-install.sh root@<unit address>
```

**Step 4. Start it.** Switch the car off, wait until the screen is dark, and switch it on again: our HMI starts.

From a release it sends that release and builds nothing. From the source it builds, sends everything as one `tar`
stream (the firmware has no `scp` or `sftp`) and runs the install there. Any `ssh` options go after the address
(`-p 2222`, `-i key`). It needs about 10 MB free in `/tmp` and on `/Data/mnt-wt`. `AA=on` also installs our own Android
Auto (`tools-src/nachmi-aa`) in place of the vendor daemon. The settings files already on the unit stay;
`SETTINGS=<folder>` replaces them with the files in that folder (the same files as the stick's `nachmi/`,
`how-to-interact-with-unit.md`).

### From a USB stick only (units with the custom script loader, no SSH)

**Step 1. Fill the stick** from the source (`DRIVE=E:` for another drive letter):

```sh
AUTOSTART=on bootstart/stick-push.sh nachmi-install
```

**Step 2. Put the stick in the car** with the unit on. The script loader (`nacap-loader`, not part of the vendor firmware) runs the install.

**Step 3. Wait for the blinks.** The screen blinks 5 times when done, 2 slow blinks when it failed. Either way the log
is `NACHMI-INSTALL.log` on the stick.

### Going back and reading the logs

The other bootstart scripts (`nachmi-off`, `nachmi-on`, `nachmi-rollback`, `nachmi-uninstall`) need nothing on a
stick and run over SSH the same way. Each writes its log into the folder it is given:

```sh
ssh root@<unit address> 'cat >/tmp/n.cmd && sh /tmp/n.cmd /tmp; cat /tmp/NACHMI-OFF.log' <bootstart/nachmi-off.cmd
```

`nachmi-off` brings the vendor HMI back at once and from every boot after; `nachmi-uninstall` removes everything
but the logs. What each one does: `bootstart/README.md`, phase 3. The drive logs are in
`/mnt/mmc_ovip_rw/nachmi/logs/` (`run-<n>/`, one per boot) and `/Data/mnt-wt/nachmi/logs/gate.log`:
`ssh root@<unit address> 'tar -cf - -C /mnt/mmc_ovip_rw/nachmi logs' | tar -xf -` fetches them.

## Credits

- [nac_unchained](https://github.com/Omelnyk55/nac_unchained) by Omelnyk55: the ideas behind the rear camera
  improvements (its feature 08, "Rear Camera Tweaks"), the debloat of the vendor diagnostics (its feature 07) and
  Android Auto's map and turns on the instrument cluster (its feature 06, "AA Proxy Cluster Map"). No
  code from it is used here: nac_unchained is under the PolyForm Noncommercial licence; nachmi's versions are written
  from our own reading of the firmware.

## Licence

GPL-3.0 (`LICENSE`). `tools-src/nachmi-aa/openauto/` is taken from opencardev/openauto (GPLv3, see its `SOURCE`
and `NACHMI.md`). The submodules keep their own licences: aasdk GPLv3
(github.com/RWL-Dittrich/aasdk), libimxvpuapi LGPL 2.1 (github.com/RWL-Dittrich/libimxvpuapi).
