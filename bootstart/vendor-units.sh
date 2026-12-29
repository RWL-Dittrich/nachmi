#!/bin/sh
# vendor-units.sh - the vendor HMI's units, one per line: every unit that runs a Wayland client (the rule of
# scripts/unit/nachmi.cmd and of the vendor's /usr/bin/recovery) plus SurfaceManager (it hides windows it does not
# know), without the Android Auto daemon (it serves our HMI too; dropin-aa.conf). Used by the install (drop-ins) and
# by run.sh (restore). $1: root directory (dry run), default /.
# Also the speech service (a Wayland client its unit does not say so of): with our HMI it never reports ready, so
# systemd kills it after 120 s and the vendor recovery restarts it, 3 times a boot (car logs 2026-11-07); owner,
# 2026-11-08: "shut it down then on startup, it consumes CPU".
R=${1:-}
grep -l 'platform wayland' "$R"/etc/systemd/system/*.service "$R"/lib/systemd/system/*.service 2>/dev/null \
    | xargs -n1 basename | sort -u | grep -vxF oip-pi-androidauto.service
echo ovip-sys-hmi-uifwksurfacemanager.service
echo ovip-sys-speech-app.service
# And GenKit, the vendor navigation's map renderer for the instrument cluster (no Wayland client: it draws on /dev/fb2
# through the vendor window manager as its "NAV" client). Without navapp it has nothing to show, and while it lives the
# window manager refuses nachmi-aa as NAV, which draws the phone's map there (notes/cluster-display.md; idea of the
# phone's map on the cluster: nac_unchained feature 06, author Omelnyk55).
echo genkit.service
# And five diagnostics that only pipe measurements into the DLT log (top, top for memory, an MQTT netstat loop,
# gmem_info, df): nothing on the unit reads them; about 10 % of one core together (nac_unchained's bench, same firmware) (owner, 2026-12-16: debloat).
printf '%s.service\n' top topmem conn-mqtt-healthy-monitor ovip-sys-gmem-info ovip-sys-diskfree-statistic
