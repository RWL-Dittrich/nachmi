# CLAUDE.md

Read `AGENTS.md` first — it is the operating manual for this workspace
(firmware layout, HMI architecture, toolchain, conventions).

Quick facts:

- **Layout (2026-11-19; submodules 2026-12-16):** `~/nachmi` is the workspace and is not a git repo. The repo is
  `~/nachmi/git/nachmi`; our forks of aasdk and libimxvpuapi (github.com/RWL-Dittrich, branch `nachmi`) are its
  submodules `aasdk/` and `libimxvpuapi/` at the top of the repo (change them there, commit and push in the fork, then commit the bump
  here). `newhmi`, `scripts`, `bootstart`, `tools-src`, `docs`, `openauto`, `env.sh` and this file in
  `~/nachmi` are links into `git/nachmi` (`scripts/link-workspace.sh`), so the paths below still hold; run git in `~/nachmi/git/nachmi`.
  `work/`, `original-firmware/`, `notes/`, `bin/` (tool launchers), `project-status.md` are in the workspace only, never in git: nothing
  gathered from the car goes into the repo (ADR-0018).

- `source ~/nachmi/env.sh` before doing anything.
- Vendor firmware tree: `$NACHMI_ROOTFS` (complete, ARM 32-bit hard-float, Qt 5.5,
  Wayland compositor `wayland-viv-compositor`).
- Apps are Qt/QML clients started by `ovip-*.service` units, with binaries under
  `/usr/bin/ovip/<Category>/` and resources under `/usr/share/ovip/`.
- `original-firmware/README.md` is the step-by-step walkthrough of the tree.
- `how-to-interact-with-unit.md` explains how to prepare `.cmd` scripts for the
  unit and read their logs back.
- `ghidra-re` (Ghidra 12.2, cached under `work/`) reads the binaries;
  `run-arm` runs them under qemu-user with the firmware as sysroot.
- Goal: a replacement HMI for the centre display, packaged like a vendor app so
  the original UI can be kept as a fallback.
- After every car run, run `scripts/stick-collect.sh <name>`: it archives everything the
  scripts left on the stick into `work/stick-archive/<date>-<name>/` (MD5-verified) and
  then clears it from the stick. Only pending `*.cmd` files stay. Always do this. It defaults to stick `F:`;
  for the second stick use `DRIVE=D: scripts/stick-collect.sh <name>`.
- **Two sticks, two jobs. F: is the deploy stick** (our HMI in `nachmi/`, install and test scripts).
  **D: is the logs/glovebox stick** (`grab.persistent.cmd` copies the unit's logs to it on every insertion).
  Logs from a drive are on D:, so collect them with `DRIVE=D: scripts/stick-collect.sh <name>`.
  Never put a script on F: (or any stick) unless the owner asked for that script on that stick. If unsure which
  stick holds what, ask first. (2026-11-09: logs were on D:, and `nachmi-logs.cmd` was wrongly put on F:.)
- To put the current HMI on the stick: `scripts/stick-push.sh <name>` (builds, runs stick-collect, which keeps
  `nachmi/`, then copies only changed files; about 25 s). Checks: `sh newhmi/test/checks.sh` runs all of them at once (about 24 s, after `sh newhmi/build-host.sh`; perf only when asked: `checks.sh perf`).
  Both builds (`build-host.sh`, `build.sh`) compile in parallel and only what changed (`newhmi/objs.mk`): about 5 s in full,
  2 s after one changed file. `bash bootstart/test/dryrun.sh` (boot scripts, firmware chroot): about 65 s.
- Our HMI is in `newhmi/` (see its README); its look comes from the "nachmi HMI" design system
  (https://claude.ai/artifact/2oESqmXYVJQqjfRwPUzuE7), which leads `newhmi/qml/Theme.qml`.
  **First thing in every session, read it with the Artifact tool:** `action: read`, that URL,
  `paths: ["project/README.md", "project/tokens.json"]` (a read without `paths` returns only the type wrapper).
  For screen work also read `project/components/HomeScreen/README.md` / `ClimateScreen/README.md`. It is the
  source of truth, not the QML. If the read fails, say so.
  `scripts/unit/nachmi.cmd` runs it on the car and restores the vendor HMI when it exits.
- **Changelog:** every push to `main` is a release, and `CHANGELOG.md` holds only the changes since the last
  release: before each push, replace its bullets with what this push changes for someone using nachmi (not
  internal refactors), keeping the `# Changes since the last release` heading. The release workflow puts the file,
  without that heading, in the release description; it is not in the zip. A push without new bullets repeats the
  previous release's notes.
- `project-status.md` is the current state (now / done / next / risks); update it
  when work lands. Decisions are ADRs in `docs/decisions/` (copy `0000-template.md`,
  add a row to `docs/decisions/README.md`).
