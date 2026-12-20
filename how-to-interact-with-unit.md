# How to interact with the unit (script workflow)

The e-208 head unit runs a small **development helper service** that executes
scripts from a USB stick. That is the normal way to run something on the unit:
put a `.cmd` file on a FAT32 stick, insert it, read the log it leaves behind.

No rebuild, no display interaction, no network needed.

---

## 1. The service on the unit

| Item | Value |
|---|---|
| systemd unit | `nacap-loader.service` (enabled, starts at boot) |
| watcher script | `/var/nacap/w.sh` |
| its log | `/var/nacap/loader.log` (on the unit) |
| poll interval | every 3 s, over all mounted `vfat` filesystems |
| trigger | any file named `<name>.cmd` in the root of the stick |
| rename | the file becomes `<name>.done` **before** it runs (so it runs once) |
| persistent | `<name>.persistent.cmd` is **not** renamed: it runs once per insertion of its stick, again on the next (loader `scripts/unit/nacap-w.sh`, 2026-10-31; the unit runs it once it is installed, see below) |
| identity | scripts run as **root** |
| feedback | the screen blinks **3×** when a script is picked up |
| stop | a file named `nacap-stop` in the stick root stops the current instance |

`$1` of your script is the stick's mount point (e.g. `/media/CC5D-BE82`). Use it
for anything you want to read or write on the stick; never hard-code the volume
name.

## 2. Preparing a script

1. Write a plain POSIX shell script (BusyBox **1.21.1 `ash`** — no bashisms).
   This ash has **no `command` builtin** (`command -v x` fails with "command: not found"; use
   `[ -x /usr/bin/x ]`), and its `grep -x` never matches unless combined with `-F` (`grep -qxF`).
   `busybox sh -n` only checks syntax; it misses both.
2. Start with `#!/bin/sh`, set `PATH`, and redirect your own output to a log on
   the stick.
3. Keep it short (seconds, not minutes) and make it safe to re-run.
4. Name it `<something>.cmd`, copy it to the root of the FAT32 stick.
5. Insert the stick, wait a few seconds, pull it, read the log.

Minimal template:

```sh
#!/bin/sh
# hello.cmd - runs on the unit as root
M="$1"                       # stick mount point
L="$M/HELLO.log"
exec >"$L" 2>&1              # everything below lands in HELLO.log
echo "=== hello $(date) ==="
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH

id
uname -a
uptime

echo "=== done ==="
sync                          # flush before the stick is pulled
```

Copy it into place from Windows/WSL:

```powershell
robocopy \\wsl.localhost\Ubuntu\home\robin\nachmi C:\Temp\nachmi /E     # refresh the docs/tools
Copy-Item C:\Temp\nachmi\hello.cmd F:\hello.cmd -Force
```

```bash
# or from WSL, if the stick is attached to Windows as F:
sudo mount -t drvfs F: /mnt/f
cp hello.cmd /mnt/f/
sync
sudo umount /mnt/f
```

## 3. Rules and gotchas

- **FAT32 only**, label `NACMEDIA`, 16 KiB clusters. The stick is mounted
  `ro,noexec`, so the service runs your file as `sh <file>` — a script is fine,
  a compiled binary is not.
- The service remounts the stick read-write before running, but do it yourself
  too if you write early: `mount -o remount,rw "$M" 2>/dev/null`.
- **The script runs once.** Rename `<name>.done` back to `<name>.cmd` to run it
  again (or copy it fresh). Or name it `<name>.persistent.cmd`: it then runs every time the stick is plugged
  in (needs the loader from `scripts/unit/nacap-w.sh` as `/var/nacap/w.sh`; the original is kept in
  `/var/nacap/backup/w.sh.before-persistent`; active from the next start of the unit).
- **Do not pull the stick while a script is running.** A script that was
  interrupted at a bad moment can leave the FAT dirty; Windows will then show
  "Full Repair Needed" and you fix it with `chkdsk F: /f`.
- Keep the stick minimal. Extra *media* files change the media scan on every
  insertion; extra `.cmd` files run automatically. Only keep what you need.
- Never put the `NACSEMI` / `.id` stick in the unit at the same time. That stick (D:) was wiped on 2026-11-03 to
  become the glovebox restore stick (`nachmi-off.cmd`); its `ID` / `.id` (`engineering_mode=1`) and log exports are
  in `work/stick-backup/2026-11-03-D-nacsemi/` (MD5 list next to it). Copy `ID` and `.id` back to a stick root to
  have it again.
- The unit's root filesystem is **read-only** at runtime. Writable places:
  `/var` (ubifs, persists), `/Data/mnt-wt` (ubifs, persists), `/tmp` and `/run`
  (tmpfs, lost on reboot). If you rewrite something on `/`, remount it rw first
  and put it back to `ro` when you are done — and only for a deliberate,
  documented change.
- A reboot wipes `/tmp`; the helper service itself comes back from
  `/var/nacap/w.sh`, so your workflow survives reboots.

## 4. Useful commands on the unit

All of these are BusyBox applets and are present:

```
sh ash awk sed grep egrep cat cut tr sort uniq head tail
find xargs test expr basename dirname mktemp md5sum sha256sum
dd df du ls cp mv rm mkdir ln touch stat readlink realpath
ps top kill killall sleep usleep date uptime free
ifconfig ip route netstat ping nc wget
mount umount sync dmesg logread
tar gzip hexdump od vi less more printf echo env id whoami uname
```

Examples you will reach for often:

```sh
# what the display/wifi stack is doing
ps | grep -E "DispMgrDaemon|wayland|hostapd|wpa|connman"
ip addr
iwconfig

# services
systemctl status --no-pager nacap-loader.service
systemctl list-units --type=service --no-pager | head -40

# kernel messages about the panel / GPU / SDIO
dmesg | tail -50
logread | tail -50

# what the helper service has run so far
tail -30 /var/nacap/loader.log

# free space / mounts
df -h
cat /proc/mounts
```

## 5. Capturing results

Write everything the agent needs into one file on the stick:

```sh
exec >"$M/REPORT.log" 2>&1
```

If you produce binary data (a framebuffer, a dump), write it next to the log and
keep the total size modest. The stick is the only channel back to the PC, so a
script that fails should still leave a log that says how far it got.

## 6. When nothing happens

| Symptom | Check |
|---|---|
| no blinks, no log | stick not FAT32, no `.cmd` in the root, or the loader service is not running (`systemctl status nacap-loader` via another script) |
| 3 blinks but no log | script died before `exec`/write; check that `$1` is used, and that the first line is `#!/bin/sh` |
| log exists but truncated | stick pulled too early — wait for `sync` to finish |
| `Full Repair Needed` in Windows | `chkdsk F: /f` (the FAT was caught mid-write) |
| nothing after a fresh boot | the helper service starts from `/var/nacap/w.sh`; if that file was removed, the unit falls back to the stick-based bootstrap |

## 7. Conventions for scripts kept in this repo

- Store them in `~/nachmi/scripts/unit/` with a matching `.cmd` name.
- One purpose per script; log with a header (`date`, `id`, `uname`).
- Never hard-code the mount point or the volume label; always use `$1`.
- End with `sync` and a clear `=== done ===` marker so a partial log is obvious.
- Document each script in a comment: what it does, what it writes, and what a
  successful run looks like.
- Before a script goes on the stick: dry-run it with `scripts/unit-dryrun.sh` (ADR-0006).
- After every car run: `scripts/stick-collect.sh <name>` archives everything the
  scripts left on the stick into `work/stick-archive/<date>-<name>/` and clears it,
  so the stick only ever holds pending `.cmd` files. There are two sticks: `F:` (SanDisk, the default) and
  `D:` (Kingston, one 30 GiB FAT32 partition); for D: run `DRIVE=D: scripts/stick-collect.sh <name>`.
