#!/bin/sh
# devnet.sh - the privileged half of the HMI's developer settings (src/dev/DevNetwork, design SettingsScreen):
# SSH for root, the car's own hotspot, and the undo of all of it. Runs on the unit as root, next to nachmi-hmi
# (nachmi.cmd copies both to /tmp/nachmi). Joining a Wi-Fi network is done by the HMI over connman (it needs a
# passphrase agent); this script only records it, so `restore` can leave it again.
#
#   devnet.sh ssh-on IFACE PASSWORD   SSH server on, root's password = PASSWORD, port 22 open on IFACE
#   devnet.sh ssh-off IFACE           port 22 closed on IFACE; server off when no interface is left
#   devnet.sh hotspot-on|hotspot-off  the car's own hotspot (vendor wifimgr), with its stored name and password
#   devnet.sh addr IFACE              the interface's IPv4 address, or nothing
#   devnet.sh wifi-joined SERVICE FAVOURITE   record a network the HMI joined (FAVOURITE 1: it was saved before)
#   devnet.sh restore                 undo everything above that is still recorded; safe to run twice
#
# Nothing else is changed for good: root's account is a bind mount of a tmpfs copy of /etc/passwd (the firmware's root
# is locked, `root:*`, shell /bin/false), the firewall rules and the server live until restore or reboot, the
# hotspot is only switched with ApEnable/ApDisable and ApSetTetherMode (never ApWriteConfig, which writes to /Data;
# ApEnable starts hostapd with the stored config), and a network the car
# did not know before is removed from connman again.
S=${NACHMI_DEV_DIR:-/tmp/nachmi/dev}
# The one thing kept on the car (the owner's choice, 2026-10-31, ADR-0013): the SSH host keys, so a laptop sees the
# same fingerprint every run. Our own folder on the writable flash; `rm -r /Data/mnt-wt/nachmi` removes it.
P=${NACHMI_PERSIST:-/Data/mnt-wt/nachmi/ssh}
B=$(cd "$(dirname "$0")" && pwd)
DB=$B/dropbear
WIFI="--system --print-reply --dest=com.contiautomotive.WIFI.MgrService /com/contiautomotive/WIFI/WIFIObject com.contiautomotive.WIFIManager"
mkdir -p "$S"
log() { echo "devnet: $*" >&2; }

# wifimgr has no introspection. ApSetTetherMode takes a uint32 (dev1): 1/2 = internet sharing (NAT) on/off only.
tether() {
    for t in uint32 int32 byte; do
        out=$(dbus-send $WIFI.ApSetTetherMode $t:"$1" 2>&1) && { log "ApSetTetherMode $t:$1 ok"; return 0; }
        case "$out" in *already*) log "ApSetTetherMode $1: $out"; return 0 ;; esac
        log "ApSetTetherMode $t:$1: $out"
    done
    return 1
}

# The access point itself (hostapd on unifi1 with the stored config, wifimgr's enable handler): ApEnable /
# ApDisable; their arguments were not seen, so first none, then one uint32.
ap() {
    for a in "" uint32:1; do
        out=$(dbus-send $WIFI.$1 $a 2>&1) && { log "$1 ${a:-()} ok"; return 0; }
        log "$1 ${a:-()}: $out"
    done
    return 1
}

# Hotspot off. wifimgr's ApDisable refuses after our ApEnable ("WiFi manger not ready or AP not in service!": its
# status stays 31 although hostapd runs, dev3/dev5), so if hostapd is still up we stop what ApEnable started:
# hostapd and the hotspot's dnsmasq, and unifi1 back down without an address, as at boot. wifimgr does not
# restart them (checked on the car, 2026-10-31).
ap_off() {
    tether 2
    ap ApDisable
    if ps w | grep -q "[h]ostapd .*shim-hostapd.conf"; then
        killall hostapd 2>/dev/null
        for p in $(ps w | awk '/[d]nsmasq .*wifi\/node/ {print $1}'); do kill "$p"; done
        ip -4 addr flush dev unifi1 2>/dev/null; ip link set unifi1 down 2>/dev/null
        log "hotspot stopped by hand (hostapd, dnsmasq, unifi1 down)"
    fi
}

server_up() { [ -f "$S/dropbear.pid" ] && kill -0 "$(cat "$S/dropbear.pid")" 2>/dev/null; }

ssh_on() {
    iface=$1; pw=$2
    [ -f "$DB" ] || { log "no $DB"; return 1; }
    chmod 755 "$DB" 2>/dev/null  # copied from the FAT stick without the executable bit
    [ -f "$B/sftp-server" ] && chmod 755 "$B/sftp-server"  # file transfer (tabby); Dropbear runs it from here
    [ -n "$pw" ] || { log "no password"; return 1; }
    if ! grep -q "^passwd$" "$S/undo" 2>/dev/null; then
        hash=$(cryptpw -m sha512 "$pw" 2>/dev/null) || hash=$(openssl passwd -1 "$pw") || return 1
        real=$(readlink -f /etc/passwd)
        sed "s|^root:[^:]*:\([^:]*\):\([^:]*\):\([^:]*\):\([^:]*\):.*|root:$hash:\1:\2:\3:\4:/bin/sh|" "$real" >"$S/passwd"
        grep -q '^root:\$' "$S/passwd" || { log "could not set root's password"; return 1; }
        mount --bind "$S/passwd" "$real" || return 1
        echo "$real" >"$S/passwd.target"; echo passwd >>"$S/undo"
        log "root password set (bind mount over $real)"
    fi
    if ! server_up; then
        # a host key of every type it offers: with only ed25519, a client that wants RSA (tabby) hit
        # "Failed assertion (rsa.c:164): key != NULL" and got "unexpected EOF" (dev4). The keys come with the HMI
        # are made on the car the first time and kept in $P; later runs load them (RSA takes a few seconds once).
        ln -sf "$DB" "$S/dropbearkey"
        keys=""
        for t in ed25519 ecdsa rsa; do
            [ -f "$S/hostkey-$t" ] || { cp "$P/hostkey-$t" "$S/" 2>/dev/null && chmod 600 "$S/hostkey-$t"; }
            if [ ! -f "$S/hostkey-$t" ]; then
                "$S/dropbearkey" -t $t -f "$S/hostkey-$t" >/dev/null 2>&1 || log "no $t host key"
                mkdir -p "$P" && chmod 700 "$P" && cp "$S/hostkey-$t" "$P/" && chmod 600 "$P/hostkey-$t" && sync \
                    && log "new $t host key, kept in $P"
            fi
            [ -f "$S/hostkey-$t" ] && keys="$keys -r $S/hostkey-$t"
        done
        # in the foreground with its log in a file (NACHMI-dropbear.log): its own errors, e.g. the shell request
        "$DB" -F -E $keys -p 22 >>"$S/dropbear.log" 2>&1 &
        echo $! >"$S/dropbear.pid"
        sleep 1; server_up || { log "dropbear did not start"; cat "$S/dropbear.log" >&2; return 1; }
        log "SSH server running (pid $(cat "$S/dropbear.pid"))"
    fi
    if ! grep -q "^$iface\$" "$S/ssh-ifaces" 2>/dev/null; then
        # the car's rules as they were (NACHMI-iptables.txt): dev2 hung on connect, replies seem to be dropped
        [ -f "$S/iptables.txt" ] || iptables-save >"$S/iptables.txt" 2>&1
        # both directions: the car's OUTPUT chain only lets listed traffic out (its rule files open OUTPUT too)
        iptables -I INPUT -i "$iface" -p tcp --dport 22 -j ACCEPT && echo "$iface" >>"$S/ssh-ifaces"
        iptables -I OUTPUT -o "$iface" -p tcp --sport 22 -j ACCEPT
        log "port 22 open on $iface (in and out)"
    fi
}

ssh_off() {
    iface=$1
    if grep -q "^$iface\$" "$S/ssh-ifaces" 2>/dev/null; then
        # did packets reach our rules? (counters: packets bytes ...)
        log "port 22 on $iface: in $(iptables -L INPUT -v -n 2>/dev/null | awk -v i="$iface" '$6 == i && /dpt:22/ {print $1 " packets"; exit}')," \
            "out $(iptables -L OUTPUT -v -n 2>/dev/null | awk -v i="$iface" '$7 == i && /spt:22/ {print $1 " packets"; exit}')"
        iptables -D INPUT -i "$iface" -p tcp --dport 22 -j ACCEPT
        iptables -D OUTPUT -o "$iface" -p tcp --sport 22 -j ACCEPT
        grep -v "^$iface\$" "$S/ssh-ifaces" >"$S/ssh-ifaces.new"; mv "$S/ssh-ifaces.new" "$S/ssh-ifaces"
        log "port 22 closed on $iface"
    fi
    [ -s "$S/ssh-ifaces" ] && return 0
    server_up && { kill "$(cat "$S/dropbear.pid")"; log "SSH server stopped"; }
    rm -f "$S/dropbear.pid"
    if grep -q "^passwd$" "$S/undo" 2>/dev/null; then
        umount "$(cat "$S/passwd.target")" && log "root password back to the car's"
        grep -v "^passwd$" "$S/undo" >"$S/undo.new"; mv "$S/undo.new" "$S/undo"
    fi
}

case "$1" in
ssh-on) ssh_on "$2" "$3" ;;
ssh-off) ssh_off "$2" ;;
hotspot-on)
    ap ApEnable && { grep -q "^hotspot$" "$S/undo" 2>/dev/null || echo hotspot >>"$S/undo"; tether 1; } ;;
hotspot-off)
    ap_off; grep -v "^hotspot$" "$S/undo" >"$S/undo.new" 2>/dev/null; mv "$S/undo.new" "$S/undo" ;;
addr)
    ip -4 addr show "$2" 2>/dev/null | awk '/inet /{sub("/.*", "", $2); print $2; exit}' ;;
wifi-joined)
    echo "wifi $2 $3" >>"$S/undo" ;;
restore)
    for i in $(cat "$S/ssh-ifaces" 2>/dev/null); do ssh_off "$i"; done
    ssh_off none  # server and password even when no port was open
    grep "^wifi " "$S/undo" 2>/dev/null | while read -r _ svc fav; do
        dbus-send --system --print-reply --dest=net.connman "$svc" net.connman.Service.Disconnect >/dev/null 2>&1
        [ "$fav" = 1 ] || dbus-send --system --print-reply --dest=net.connman "$svc" net.connman.Service.Remove >/dev/null 2>&1
        log "left $svc$([ "$fav" = 1 ] || echo " and forgot it")"
    done
    grep -q "^hotspot$" "$S/undo" 2>/dev/null && ap_off
    rm -f "$S/undo"
    log "restored" ;;
*)
    echo "usage: devnet.sh ssh-on IFACE PASSWORD | ssh-off IFACE | hotspot-on | hotspot-off | addr IFACE |" \
         "wifi-joined SERVICE FAVOURITE | restore" >&2
    exit 2 ;;
esac
