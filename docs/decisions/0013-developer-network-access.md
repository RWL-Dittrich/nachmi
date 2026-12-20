# ADR-0013: Developer access over Wi-Fi from the HMI's Settings, undone when the HMI ends

- **Status:** Proposed
- **Date:** 2026-10-31
- **Area:** frontend
- **Related:** ADR-0012 (code structure), design SettingsScreen / PasswordKeyboard, `newhmi/scripts/devnet.sh`

## Context

Every change to the unit needs a USB stick walked to the car and back. The unit has Wi-Fi (CSR chip, `unifi0`
client run by connman 1.33, `unifi1` access point run by the vendor `wifimgr` with hostapd and dnsmasq), but no SSH
server, root is locked (`root:*`, shell `/bin/false`, no shadow file), and the firmware is read-only. Our rule:
nothing on the unit is changed for good.

## Decision

A Settings screen with a Developer tab: join a Wi-Fi network, switch the car's own hotspot, and SSH for root on
either, with a password made up at HMI start and shown on screen.
- Joining goes through connman with our own passphrase agent (`net.connman.Agent`); a network the car did not know
  before is removed again when left.
- The hotspot is the vendor's, switched only with `wifimgr.ApSetTetherMode` (its stored name and password, read
  with `ApReadConfig`; never `ApWriteConfig`, which writes to `/Data`).
- SSH is Dropbear 2022.83 built for the unit (`tools-src/dropbear`), keys and state in `/tmp/nachmi/dev`; root's
  login is a bind mount of a tmpfs copy of `/etc/passwd` with the password hash and `/bin/sh`; port 22 is opened
  per interface with an `iptables` rule.
- `devnet.sh` does the privileged steps and keeps an undo record; `devnet.sh restore` runs when the HMI exits
  (DevNetwork's destructor) and again from `nachmi.cmd` (HMI crash, stick pull). A reboot undoes all of it too.

## Alternatives considered

- Telnet (busybox): no encryption on a hotspot others can join.
- A permanent root password or SSH service in the firmware: breaks the "nothing changed for good" rule.
- Our own hostapd on `unifi1`: would fight `wifimgr`, which owns that interface.
- Credentials from a file on the stick instead of an on-screen keyboard: the stick is what we want to stop carrying.

## Consequences

- One stick run with this build, then development can continue over SSH while the HMI runs.
- Root's password is visible on the car's screen while SSH is on; it changes every HMI start.
- connman stores a joined network in its own storage until it is removed again on leave/restore.
- dev1 (2026-10-31): joining works (a phone hotspot, address 10.90.200.148, left and forgotten again).
  `ApSetTetherMode` takes a uint32 and only switches NAT (`start_ipfwmasq unifi1 0|1`, decompiled); the access
  point is wifimgr's enable handler (kills hostapd, starts `hostapd -B /Data/mnt-wt/wifi_node/shim-hostapd.conf`),
  now called with `ApEnable`/`ApDisable` (arguments not seen: none first, then a uint32). Dropbear stayed "missing":
  the FAT stick has no executable bit; nachmi.cmd and devnet.sh now set it.
- dev2: Wi-Fi join, hotspot (ApEnable, 172.31.254.1) and Dropbear all came up, but SSH hung on connect from both
  sides. The vendor rule files open OUTPUT as well as INPUT, so OUTPUT drops by default: the server's replies never
  left. devnet.sh now opens port 22 both ways, saves the car's rules (`NACHMI-iptables.txt`) and logs how many
  packets hit each rule.
- dev3: the car's filter table is `INPUT DROP`, `FORWARD DROP`, `OUTPUT DROP` (`NACHMI-iptables.txt`); with port 22
  open both ways SSH connected and the password was accepted (25 packets in, 24 out), but "PTY allocation request
  failed" and "shell request failed": the cross-built Dropbear had neither openpty (no `libutil.so` in the
  sysroot) nor /dev/ptmx (configure cannot check device files when cross compiling). Rebuilt with both; Dropbear
  now runs in the foreground with its log on the stick (`NACHMI-dropbear.log`).

## Where to look

`newhmi/src/dev/DevNetwork.*`, `newhmi/scripts/devnet.sh`, `newhmi/qml/modules/Settings.qml`,
`newhmi/test/dev-check.sh`, `newhmi/test/devnet-dry.cmd`, `tools-src/car-emulator/wifi.py`.

## Update 2026-10-31: host keys kept on the car

dev4: logins work with the Windows ssh client; tabby (wants an RSA host key) failed with "unexpected EOF"
(Dropbear: "Failed assertion (rsa.c:164): key != NULL" with only an ed25519 key). Dropbear now has ed25519, ECDSA
and RSA host keys. At the owner's request they are made on the car at the first SSH start and kept in
`/Data/mnt-wt/nachmi/ssh/` (persistent UBIFS, our own folder; not the encrypted `public/efs`), so the fingerprint
stays the same across runs. This is the one exception to "nothing changed for good"; `rm -r /Data/mnt-wt/nachmi`
removes it.
