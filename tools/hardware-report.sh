#!/system/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Read-only inventory for recovery and the CM7 ramdisk. Exclude device IDs.
entry() {
    if [ -r "$1" ]; then
        value=$(cat "$1" 2>/dev/null) || return 0
        printf '%s %s\n' "$1" "$value"
    fi
}
uname -r
for ev in /sys/class/input/event*; do
    entry "$ev/device/name"
    entry "$ev/device/capabilities/key"
    entry "$ev/dev"
done
for obj in /sys/class/power_supply/*; do
    for prop in type online status health capacity current_now voltage_now temp; do
        entry "$obj/$prop"
    done
done
for obj in /sys/class/backlight/*; do
    entry "$obj/max_brightness"
    entry "$obj/brightness"
done
for obj in /sys/class/thermal/thermal_zone*; do entry "$obj/type"; done
for obj in /sys/class/kgsl/kgsl-3d0/gpu_model /sys/class/kgsl/kgsl-3d0/dev \
    /sys/class/misc/tspdrv/dev /sys/class/misc/ion/dev /sys/class/misc/btpower/dev \
    /sys/class/drm/card0-DSI-1/enabled /sys/class/drm/card0-DSI-1/modes \
    /sys/class/video4linux/*/name /sys/class/remoteproc/*/state /sys/class/subsys/*/name \
    /sys/class/net/*/operstate /sys/power/state /sys/power/mem_sleep /proc/asound/cards; do
    entry "$obj"
done
for dev in /sys/class/block/*; do
    label=$(sed -n 's/^PARTNAME=//p' "$dev/uevent")
    case "$label" in
        modem_a|dsp_a|persist|sns|super|userdata|metadata) echo "$label ${dev##*/} $(cat "$dev/size")" ;;
    esac
done
cut -d' ' -f1 /proc/modules |sort
