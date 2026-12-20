#!/bin/sh
# hwinfo.cmd - read-only hardware inventory of the unit: CPU, clocks, RAM, storage, display, GPU, USB,
# network, thermal, kernel. Nothing on the unit is changed.
#
# Needs on the stick:  nothing else.
# Writes on the stick: HWINFO.log (summary) and hwinfo/ (full dumps: cpuinfo, meminfo, iomem, dmesg, lsmod,
#                      interrupts, mounts, partitions, mtd, ubi, usb, network, thermal).
# On the unit:         only reads /proc, /sys and runs informational applets. Nothing is stopped or written.
# Success:             every section filled, then "=== done ===". Takes a few seconds.
# On the panel:        3 blinks (loader) ... 5 quick blinks = done, pull it.

M="$1"
mount -o remount,rw "$M" 2>/dev/null
exec >"$M/HWINFO.log" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
echo "=== hwinfo $(date) ==="
id; uname -a; uptime
O="$M/hwinfo"
rm -rf "$O"; mkdir -p "$O"

# print each readable file as "path: value" (one-line attributes)
show() { for f in "$@"; do [ -r "$f" ] && echo "$f: $(cat "$f" 2>/dev/null | tr '\n' ' ')"; done; }

# End signal on the panel: $1 blinks of $2 s dark / $3 s light. Backlight levels are put back as they were.
blinks() {
    i=0
    while [ $i -lt "$1" ]; do
        for b in /sys/class/backlight/*/brightness; do
            s=/tmp/nachmi-bl-$(basename "${b%/brightness}")
            [ -w "$b" ] && cat "$b" >"$s" && echo 0 >"$b"
        done 2>/dev/null
        echo 1 >/sys/class/graphics/fb0/blank 2>/dev/null; sleep "$2"
        echo 0 >/sys/class/graphics/fb0/blank 2>/dev/null
        for b in /sys/class/backlight/*/brightness; do
            s=/tmp/nachmi-bl-$(basename "${b%/brightness}")
            [ -s "$s" ] && cat "$s" >"$b" && rm -f "$s"
        done 2>/dev/null
        sleep "$3"; i=$((i + 1))
    done
}

echo; echo "--- firmware"
cat /etc/os-release
show /proc/version /proc/cmdline

echo; echo "--- SoC / board"
show /proc/device-tree/model /proc/device-tree/compatible
show /sys/devices/soc0/family /sys/devices/soc0/machine /sys/devices/soc0/soc_id /sys/devices/soc0/revision

echo; echo "--- CPU"
cp /proc/cpuinfo "$O/cpuinfo.txt"
grep -E '^(processor|model name|Processor|BogoMIPS|Features|CPU implementer|CPU architecture|CPU variant|CPU part|CPU revision|Hardware|Revision)' /proc/cpuinfo
echo "cores online: $(cat /sys/devices/system/cpu/online 2>/dev/null)  present: $(cat /sys/devices/system/cpu/present 2>/dev/null)"

echo; echo "--- CPU frequency (kHz)"
for c in /sys/devices/system/cpu/cpu[0-9]*; do
    d=$c/cpufreq
    [ -d "$d" ] || continue
    echo "$(basename $c): cur=$(cat $d/scaling_cur_freq 2>/dev/null) min=$(cat $d/cpuinfo_min_freq 2>/dev/null)" \
         "max=$(cat $d/cpuinfo_max_freq 2>/dev/null) governor=$(cat $d/scaling_governor 2>/dev/null)"
done
show /sys/devices/system/cpu/cpu0/cpufreq/scaling_available_frequencies \
     /sys/devices/system/cpu/cpu0/cpufreq/scaling_available_governors \
     /sys/devices/system/cpu/cpu0/cpufreq/related_cpus
[ -r /sys/devices/system/cpu/cpu0/cpufreq/stats/time_in_state ] && {
    echo "time_in_state (kHz, 10 ms units):"; cat /sys/devices/system/cpu/cpu0/cpufreq/stats/time_in_state; }

echo; echo "--- RAM"
free
grep -E '^(MemTotal|MemFree|MemAvailable|Buffers|Cached|SwapTotal|SwapFree|CmaTotal|CmaFree|Shmem|Slab|VmallocTotal)' /proc/meminfo
cp /proc/meminfo "$O/meminfo.txt"
# physical RAM layout (System RAM ranges include memory later reserved for GPU/VPU/CMA)
cat /proc/iomem >"$O/iomem.txt" 2>&1
echo "System RAM ranges:"; grep -i 'System RAM' /proc/iomem
show /proc/sys/vm/swappiness
cat /proc/swaps

echo; echo "--- storage"
df -h
cat /proc/mounts >"$O/mounts.txt"
cat /proc/partitions | tee "$O/partitions.txt"
echo "MTD:"; cat /proc/mtd 2>&1 | tee "$O/mtd.txt"
echo "UBI volumes:"
for v in /sys/class/ubi/ubi*_*; do
    [ -d "$v" ] && echo "$(basename $v): name=$(cat $v/name 2>/dev/null) data_bytes=$(cat $v/data_bytes 2>/dev/null) type=$(cat $v/type 2>/dev/null)"
done | tee "$O/ubi.txt"
for u in /sys/class/ubi/ubi[0-9]*; do
    case "$u" in *_*) continue ;; esac
    [ -d "$u" ] && echo "$(basename $u): mtd=$(cat $u/mtd_num 2>/dev/null) total_eb=$(cat $u/total_eraseblocks 2>/dev/null)" \
        "avail_eb=$(cat $u/avail_eraseblocks 2>/dev/null) bad_peb=$(cat $u/bad_peb_count 2>/dev/null)" \
        "eb_size=$(cat $u/eraseblock_size 2>/dev/null) max_ec=$(cat $u/max_ec 2>/dev/null)"
done
echo "eMMC / block devices:"
for b in /sys/block/*; do
    n=$(basename $b); case "$n" in loop*|ram*|zram*) continue ;; esac
    echo "$n: size=$(( $(cat $b/size 2>/dev/null || echo 0) * 512 / 1048576 )) MiB" \
         "name=$(cat $b/device/name 2>/dev/null) type=$(cat $b/device/type 2>/dev/null)" \
         "manfid=$(cat $b/device/manfid 2>/dev/null) date=$(cat $b/device/date 2>/dev/null) rev=$(cat $b/device/rev 2>/dev/null)"
done

echo; echo "--- display"
for f in /sys/class/graphics/fb*; do
    [ -d "$f" ] || continue
    echo "$(basename $f): name=$(cat $f/name 2>/dev/null) mode=$(cat $f/mode 2>/dev/null | tr '\n' ' ')" \
         "modes=$(cat $f/modes 2>/dev/null | tr '\n' ' ') virtual=$(cat $f/virtual_size 2>/dev/null)" \
         "bpp=$(cat $f/bits_per_pixel 2>/dev/null) stride=$(cat $f/stride 2>/dev/null)"
done
for b in /sys/class/backlight/*; do
    [ -d "$b" ] && echo "$(basename $b): brightness=$(cat $b/brightness 2>/dev/null) actual=$(cat $b/actual_brightness 2>/dev/null) max=$(cat $b/max_brightness 2>/dev/null)"
done

echo; echo "--- GPU (galcore)"
for p in /sys/module/galcore/parameters/*; do [ -r "$p" ] && echo "$(basename $p)=$(cat $p 2>/dev/null)"; done
grep -iE 'galcore|gpu|vivante' /proc/interrupts

echo; echo "--- thermal"
for z in /sys/class/thermal/thermal_zone*; do
    [ -d "$z" ] || continue
    echo "$(basename $z): type=$(cat $z/type 2>/dev/null) temp=$(cat $z/temp 2>/dev/null) mode=$(cat $z/mode 2>/dev/null)"
    for t in $z/trip_point_*_temp; do
        [ -r "$t" ] && echo "   $(basename $t)=$(cat $t) type=$(cat ${t%_temp}_type 2>/dev/null)"
    done
done | tee "$O/thermal.txt"

echo; echo "--- USB"
lsusb 2>&1
for d in /sys/bus/usb/devices/*; do
    [ -r "$d/idVendor" ] && echo "$(basename $d): $(cat $d/idVendor):$(cat $d/idProduct) speed=$(cat $d/speed 2>/dev/null)" \
        "manufacturer=$(cat $d/manufacturer 2>/dev/null) product=$(cat $d/product 2>/dev/null)"
done | tee "$O/usb.txt"

echo; echo "--- network"
ip -o link 2>&1 | tee "$O/network.txt"
ip -o addr 2>&1 | tee -a "$O/network.txt"

echo; echo "--- vehicle micro-controller (vuc) devices"
ls -l /dev/vuc_* 2>&1
ls /sys/bus/vuc/devices /sys/bus/vuc/drivers 2>&1

echo; echo "--- kernel"
lsmod >"$O/lsmod.txt" 2>&1; echo "modules loaded: $(($(wc -l <"$O/lsmod.txt") - 1))"
cat /proc/interrupts >"$O/interrupts.txt"
dmesg >"$O/dmesg.txt" 2>&1; echo "dmesg: $(wc -l <"$O/dmesg.txt") lines (hwinfo/dmesg.txt)"
grep -iE 'Machine|CPU:|Memory:|MemTotal|i\.MX|imx6|cpufreq|mmc[0-9]|ubi[0-9]|galcore|ldb|lvds|ipu' "$O/dmesg.txt" | head -60

echo; echo "--- load"
cat /proc/loadavg
top -b -n 1 | head -15

echo; echo "--- files"; ls -l "$O"
echo "=== done $(date) ==="
sync
blinks 5 0.2 0.3        # 5 quick blinks = finished, pull the stick
