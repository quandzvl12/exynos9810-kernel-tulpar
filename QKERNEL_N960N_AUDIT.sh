#!/system/bin/sh
# Read-only Q-Kernel Exynos9810 runtime audit for Samsung Galaxy Note9 N960N.
# Run from Termux with root: su -c 'sh /sdcard/Download/QKERNEL_N960N_AUDIT.sh'

set +e

if [ "$(id -u 2>/dev/null)" != "0" ]; then
    echo "ERROR: Run this script as root (su -c). No settings were changed."
    exit 1
fi

OUT_BASE="/sdcard/Download"
STAMP="$(date +%Y%m%d_%H%M%S 2>/dev/null)"
[ -n "$STAMP" ] || STAMP="unknown_time"
DIR_NAME="QKERNEL_N960N_AUDIT_${STAMP}"
OUT_DIR="$OUT_BASE/$DIR_NAME"
LOG="$OUT_DIR/audit.txt"

mkdir -p "$OUT_DIR" 2>/dev/null || {
    echo "ERROR: Cannot create $OUT_DIR"
    exit 1
}
exec > "$LOG" 2>&1

section() {
    echo
    echo "================================================================"
    echo " $1"
    echo "================================================================"
}

read_node() {
    LABEL="$1"
    PATH_NODE="$2"
    if [ -r "$PATH_NODE" ]; then
        echo "$LABEL ($PATH_NODE):"
        cat "$PATH_NODE" 2>/dev/null
    else
        echo "$LABEL ($PATH_NODE): unavailable"
    fi
}

section "SYSTEM"
echo "Date: $(date 2>/dev/null)"
echo "Kernel: $(uname -a 2>/dev/null)"
echo "SELinux: $(getenforce 2>/dev/null)"
for PROP in \
    ro.product.model ro.product.device ro.bootloader \
    ro.build.version.release ro.build.version.sdk \
    ro.build.version.oneui ro.build.display.id; do
    echo "$PROP=$(getprop "$PROP" 2>/dev/null)"
done

section "CPU ONLINE / HOTPLUG"
read_node "online CPUs" /sys/devices/system/cpu/online
read_node "present CPUs" /sys/devices/system/cpu/present
for NODE in \
    /sys/power/cpuhotplug/big_min_online_cpu \
    /sys/power/cpuhotplug/big_max_online_cpu \
    /sys/power/cpuhotplug/min_online_cpu \
    /sys/power/cpuhotplug/max_online_cpus \
    /sys/power/cpuhotplug/enabled \
    /sys/power/cpuhotplug/profiler; do
    read_node "hotplug" "$NODE"
done

section "CPUFREQ POLICIES"
FOUND_POLICY=0
for POLICY in /sys/devices/system/cpu/cpufreq/policy*; do
    [ -d "$POLICY" ] || continue
    FOUND_POLICY=1
    echo
    echo "--- $POLICY ---"
    for ATTR in related_cpus affected_cpus scaling_driver scaling_governor \
        scaling_available_governors scaling_available_frequencies \
        cpuinfo_min_freq cpuinfo_max_freq scaling_min_freq scaling_max_freq \
        scaling_cur_freq cpuinfo_cur_freq; do
        [ -r "$POLICY/$ATTR" ] && {
            echo "$ATTR:"
            cat "$POLICY/$ATTR" 2>/dev/null
        }
    done
    if [ -r "$POLICY/stats/time_in_state" ]; then
        echo "stats/time_in_state:"
        cat "$POLICY/stats/time_in_state" 2>/dev/null
    fi
done
[ "$FOUND_POLICY" = "1" ] || echo "No cpufreq policy directories found."

section "GPU / DEVFREQ"
for DEVFREQ in /sys/class/devfreq/*; do
    [ -d "$DEVFREQ" ] || continue
    echo
    echo "--- $DEVFREQ ---"
    for ATTR in name governor available_governors available_frequencies \
        min_freq max_freq cur_freq target_freq polling_interval trans_stat; do
        [ -r "$DEVFREQ/$ATTR" ] && {
            echo "$ATTR:"
            cat "$DEVFREQ/$ATTR" 2>/dev/null
        }
    done
done
for GPU_ROOT in /sys/devices/platform/*mali* /sys/devices/platform/*gpu*; do
    [ -e "$GPU_ROOT" ] || continue
    echo
    echo "--- GPU node: $GPU_ROOT ---"
    ls -la "$GPU_ROOT" 2>/dev/null | head -n 100
    for ATTR in gpu_cur_clock gpu_max_clock gpu_max_clock_limit gpu_min_clock \
        gpu_dvfs_start_clock gpu_dvfs_polling_time dvfs_max_lock dvfs_min_lock \
        gpu_clock gpu_freq gpu_available_frequencies; do
        [ -r "$GPU_ROOT/$ATTR" ] && read_node "$ATTR" "$GPU_ROOT/$ATTR"
    done
done

section "THERMAL ZONES"
for ZONE in /sys/class/thermal/thermal_zone*; do
    [ -d "$ZONE" ] || continue
    TYPE="$(cat "$ZONE/type" 2>/dev/null)"
    TEMP="$(cat "$ZONE/temp" 2>/dev/null)"
    echo "$ZONE type=$TYPE temp_raw=${TEMP:-unavailable}"
    for TRIP in "$ZONE"/trip_point_*_temp; do
        [ -r "$TRIP" ] || continue
        echo "  $(basename "$TRIP")=$(cat "$TRIP" 2>/dev/null)"
    done
done

section "BATTERY"
for ATTR in status health capacity temp voltage_now current_now charge_counter; do
    read_node "$ATTR" "/sys/class/power_supply/battery/$ATTR"
done

section "MEMORY / VM"
read_node "/proc/meminfo" /proc/meminfo
for ATTR in swappiness dirty_ratio dirty_background_ratio \
    dirty_expire_centisecs dirty_writeback_centisecs; do
    read_node "$ATTR" "/proc/sys/vm/$ATTR"
done
if [ -r /proc/vmstat ]; then
    echo "/proc/vmstat (reclaim / paging counters):"
    grep -E '^(pgfault|pgmajfault|pgscan|pgsteal|pswp|workingset|compact_)' /proc/vmstat 2>/dev/null
fi

section "ZRAM"
for ZRAM in /sys/block/zram*; do
    [ -d "$ZRAM" ] || continue
    echo "--- $ZRAM ---"
    for ATTR in disksize comp_algorithm mm_stat io_stat bd_stat backing_dev; do
        read_node "$ATTR" "$ZRAM/$ATTR"
    done
done

section "PSI"
for PRESSURE in /proc/pressure/cpu /proc/pressure/memory /proc/pressure/io; do
    read_node "$PRESSURE" "$PRESSURE"
done

section "SCHEDULER TUNABLES"
for ATTR in sched_tunable_scaling sched_latency_ns sched_min_granularity_ns \
    sched_wakeup_granularity_ns sched_migration_cost_ns sched_nr_migrate \
    sched_boost; do
    read_node "$ATTR" "/proc/sys/kernel/$ATTR"
done

section "RELEVANT KERNEL LOGS"
dmesg 2>/dev/null | grep -iE \
    'exynos-acme|acme|hp_gov|hotplug|g3d|mali|asv|ect|dvfs|thermal|throttl|kernelsu|ksu' \
    | tail -n 250

section "AUDIT COMPLETE"
echo "Read-only audit. This script did not write CPU/GPU frequency, voltage, thermal, or governor controls."
echo "Log: $LOG"

# Create an archive when a packer is available; keep audit.txt regardless.
if command -v zip >/dev/null 2>&1; then
    (cd "$OUT_BASE" && zip -qr "$DIR_NAME.zip" "$DIR_NAME")
    echo "Archive: $OUT_BASE/$DIR_NAME.zip"
elif command -v tar >/dev/null 2>&1; then
    (cd "$OUT_BASE" && tar -czf "$DIR_NAME.tar.gz" "$DIR_NAME")
    [ -s "$OUT_BASE/$DIR_NAME.tar.gz" ] && echo "Archive: $OUT_BASE/$DIR_NAME.tar.gz"
else
    echo "Archive: unavailable; audit.txt is ready."
fi
