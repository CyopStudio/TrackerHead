#!/bin/sh
# Protects the card, so the power can be pulled at any time: from the next start on
# the card is read-only, and what programs write goes to memory. trackerhead-save
# puts settings, pairings and updates on the card. Uses the system's own overlayroot,
# as raspi-config does.
#   protect.sh on | off | state
# If the box ever doesn't start with it: put the card in a PC and add
# overlayroot=disabled to the line in cmdline.txt (a space between).
set -eu
card=/media/root-ro
timers="apt-daily.timer apt-daily-upgrade.timer man-db.timer"

fail() {
    echo "$1" >&2
    exit 1
}
active() {
    awk '$1 == "overlayroot" && $2 == "/" { found = 1 } END { exit !found }' /proc/mounts
}
root=
if active; then
    root=$card # changes must reach the card itself
fi
conf=$root/etc/overlayroot.local.conf

set_to() {
    touch "$conf"
    { grep -v '^overlayroot=' "$conf" || true; echo "overlayroot=\"$1\""; } >"$conf.new"
    mv "$conf.new" "$conf"
}
is_set() {
    [ -f "$conf" ] && grep -q '^overlayroot="tmpfs' "$conf"
}
writable() {
    [ -n "$root" ] || return 0
    exec 9>/run/trackerhead-card.lock
    flock 9
    # refused for a moment now and then: trackerhead-save tries again
    trap 'sync; echo 2 >/proc/sys/vm/drop_caches; mount -o remount,ro "$card" 2>/dev/null || true' EXIT
    mount -o remount,rw "$card"
}
in_start_image() {
    lsinitramfs "/boot/initrd.img-$(uname -r)" 2>/dev/null | grep -q 'scripts/init-bottom/overlayroot'
}

on() {
    [ "$(awk '/MemTotal/ { print $2 }' /proc/meminfo)" -gt 350000 ] ||
        fail "This Pi has too little memory to protect the card."
    if [ -z "$root" ]; then
        if ! command -v overlayroot-chroot >/dev/null; then
            { apt-get update -q && apt-get install -y -q overlayroot; } >&2 ||
                fail "Can't get overlayroot. Is the box on the internet?"
        fi
        in_start_image || update-initramfs -u >&2
        in_start_image || fail "This system can't protect the card: overlayroot isn't in its start image."
    fi
    writable
    # Logs in memory, and little of them
    mkdir -p "$root/etc/systemd/journald.conf.d"
    printf '[Journal]\nStorage=volatile\nRuntimeMaxUse=16M\n' \
        >"$root/etc/systemd/journald.conf.d/trackerhead.conf"
    # A swap file would fill the memory it is meant to help.
    if [ -d "$root/etc/rpi" ]; then
        mkdir -p "$root/etc/rpi/swap.conf.d"
        printf '[Main]\nMechanism=zram\n' >"$root/etc/rpi/swap.conf.d/50-trackerhead.conf"
    fi
    [ ! -f "$root/lib/systemd/system/dphys-swapfile.service" ] ||
        systemctl --root="$root/" --quiet disable dphys-swapfile || true
    for timer in $timers; do # downloads that would be forgotten each time
        systemctl --root="$root/" --quiet disable "$timer" 2>/dev/null || true
    done
    if ! grep -Eq '^[^#].*[[:space:]]/boot/firmware[[:space:]].*[,[:space:]]ro[,[:space:]]' "$root/etc/fstab"; then
        sed -i -E 's#^([^\#[:space:]]+[[:space:]]+/boot/firmware[[:space:]]+[^[:space:]]+[[:space:]]+[^[:space:]]+)#\1,ro#' "$root/etc/fstab"
    fi
    set_to "tmpfs:recurse=0"
    sync
}

off() {
    writable
    rm -f "$root/etc/systemd/journald.conf.d/trackerhead.conf" \
        "$root/etc/rpi/swap.conf.d/50-trackerhead.conf"
    [ ! -f "$root/lib/systemd/system/dphys-swapfile.service" ] ||
        systemctl --root="$root/" --quiet enable dphys-swapfile || true
    for timer in $timers; do
        systemctl --root="$root/" --quiet enable "$timer" 2>/dev/null || true
    done
    sed -i -E '/[[:space:]]\/boot\/firmware[[:space:]]/ s/,ro([,[:space:]])/\1/' "$root/etc/fstab"
    set_to disabled
    sync
}

case "${1:-}" in
on) on ;;
off) off ;;
state) ;;
# for install.sh: on, unless the person has chosen before
first) [ -f "$conf" ] && grep -q '^overlayroot="[a-z]' "$conf" || on ;;
*) fail "protect.sh on | off | state" ;;
esac
if active; then
    is_set && echo "on" || echo "off after a restart"
else
    is_set && echo "on after a restart" || echo "off"
fi
