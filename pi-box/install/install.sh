#!/bin/sh
# Installs the TrackerHead box program on Raspberry Pi OS Lite (64-bit).
# Run again with a newer folder to update; the settings are kept.
set -eu
cd "$(dirname "$0")"

fail() {
    echo "STOPPED: $1"
    exit 1
}
[ "$(id -u)" = 0 ] || fail "put sudo in front: sudo sh $0"
[ "$(dpkg --print-architecture)" = arm64 ] ||
    fail "this is a 32-bit system. Write the card again with Raspberry Pi OS Lite (64-bit)."
[ -f trackerhead-box ] || fail "trackerhead-box is missing, copy the whole folder."
command -v bluetoothctl >/dev/null || fail "Bluetooth is missing, use Raspberry Pi OS Lite (64-bit)."

# The card's first partition can't mark files as programs, so copy, then try it.
install -m 755 trackerhead-box /usr/local/bin/trackerhead-box.new
if ldd /usr/local/bin/trackerhead-box.new 2>&1 | grep -i 'not found'; then
    rm /usr/local/bin/trackerhead-box.new
    fail "this system is too old for the program, use the newest Raspberry Pi OS."
fi
mv /usr/local/bin/trackerhead-box.new /usr/local/bin/trackerhead-box
install -m 755 trackerhead /usr/local/bin/trackerhead
install -m 644 trackerhead.service /etc/systemd/system/trackerhead.service
[ -f /etc/trackerhead.conf ] || install -m 644 trackerhead.conf /etc/trackerhead.conf

# Drivers: I2C for the encoders, uhid for Bluetooth LE keyboards
printf 'i2c-dev\nuhid\n' >/etc/modules-load.d/trackerhead.conf

boot=/boot/firmware/config.txt
if [ -f "$boot" ] && ! grep -q '^dtparam=i2c_arm=on' "$boot"; then
    printf '\n[all]\n# TrackerHead: I2C for the encoders\ndtparam=i2c_arm=on\n' >>"$boot"
fi

# The keyboard's own power key must not switch the Pi off.
mkdir -p /etc/systemd/logind.conf.d
printf '[Login]\nHandlePowerKey=ignore\nHandleSuspendKey=ignore\n' \
    >/etc/systemd/logind.conf.d/trackerhead.conf

command -v rfkill >/dev/null && rfkill unblock bluetooth || true
systemctl daemon-reload
systemctl enable --quiet bluetooth trackerhead
systemctl restart trackerhead
sync
echo "Installed. Now restart the Pi: sudo reboot"
