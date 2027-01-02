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
command -v python3 >/dev/null || fail "Python is missing, use Raspberry Pi OS Lite (64-bit)."
command -v bluetoothctl >/dev/null || fail "Bluetooth is missing, use Raspberry Pi OS Lite (64-bit)."

# With a protected card: all of it or nothing is put on the card (trackerhead-save).
updating=/run/trackerhead-updating
if [ ! -e $updating ]; then
    touch $updating
    trap 'rm -f $updating' EXIT
fi

# The card's first partition can't mark files as programs, so copy, then try it.
install -m 755 trackerhead-box /usr/local/bin/trackerhead-box.new
if ldd /usr/local/bin/trackerhead-box.new 2>&1 | grep -i 'not found'; then
    rm /usr/local/bin/trackerhead-box.new
    fail "this system is too old for the program, use the newest Raspberry Pi OS."
fi
mv /usr/local/bin/trackerhead-box.new /usr/local/bin/trackerhead-box
install -m 755 trackerhead /usr/local/bin/trackerhead
install -m 644 trackerhead.service /etc/systemd/system/trackerhead.service
install -m 644 trackerhead-web.service /etc/systemd/system/trackerhead-web.service
install -m 644 trackerhead-save.service /etc/systemd/system/trackerhead-save.service
[ -f /etc/trackerhead.conf ] || install -m 644 trackerhead.conf /etc/trackerhead.conf

# The settings page. A copy of this folder stays, to go back to after a bad update.
lib=/usr/local/lib/trackerhead
mkdir -p $lib
install -m 755 trackerhead-web $lib/trackerhead-web.new
mv $lib/trackerhead-web.new $lib/trackerhead-web
install -m 644 page.html $lib/page.html.new
mv $lib/page.html.new $lib/page.html
install -m 755 trackerhead-save $lib/trackerhead-save.new
mv $lib/trackerhead-save.new $lib/trackerhead-save
for script in update.sh protect.sh; do
    install -m 644 $script $lib/$script.new
    mv $lib/$script.new $lib/$script
done
if [ "$(pwd)" != "$lib/before" ]; then
    rm -rf $lib/bundle.new
    mkdir $lib/bundle.new
    cp ./* $lib/bundle.new
    rm -rf $lib/bundle
    mv $lib/bundle.new $lib/bundle
fi
if [ ! -s /etc/trackerhead-password ]; then
    # 10 characters that can't be mistaken for each other
    (umask 077 && tr -dc 'abcdefghjkmnpqrstuvwxyz23456789' </dev/urandom | head -c 10 >/etc/trackerhead-password)
fi

# Drivers: I2C for the encoders, uhid for Bluetooth LE keyboards
printf 'i2c-dev\nuhid\n' >/etc/modules-load.d/trackerhead.conf

boot=/boot/firmware/config.txt
if [ -f "$boot" ] && ! grep -q '^dtparam=i2c_arm=on' "$boot"; then
    printf '\n[all]\n# TrackerHead: I2C for the encoders\ndtparam=i2c_arm=on\n' >>"$boot" ||
        echo "NOTE: the card is protected, so I2C for the knobs isn't switched on."
fi

# The keyboard's own power key must not switch the Pi off.
mkdir -p /etc/systemd/logind.conf.d
printf '[Login]\nHandlePowerKey=ignore\nHandleSuspendKey=ignore\n' \
    >/etc/systemd/logind.conf.d/trackerhead.conf

# Whoever logs in must know that the card forgets.
cat >/etc/profile.d/trackerhead.sh <<'END'
if [ -d /media/root-ro/etc ]; then
    echo "The card is protected: only TrackerHead's settings, pairings and updates are kept."
    echo "For any other change first: sudo trackerhead protect off, then: sudo reboot"
fi
END

# The box reads Bluetooth MIDI controllers itself. With its MIDI plugin the
# Bluetooth service would keep them for itself.
unit=$(systemctl show -P FragmentPath bluetooth.service)
start=$(sed -n 's/^ExecStart=//p' "$unit" | tail -n 1)
if [ -n "$start" ]; then
    case "$start" in
    *--noplugin=*) start=$(echo "$start" | sed 's/--noplugin=/&midi,/') ;;
    *) start="$start --noplugin=midi" ;;
    esac
    drop=/etc/systemd/system/bluetooth.service.d/trackerhead.conf
    printf '[Service]\nExecStart=\nExecStart=%s\n' "$start" >/tmp/trackerhead-bluetooth
    if ! cmp -s /tmp/trackerhead-bluetooth $drop; then
        mkdir -p "$(dirname $drop)"
        cp /tmp/trackerhead-bluetooth $drop
        systemctl daemon-reload
        systemctl try-restart bluetooth
    fi
    rm /tmp/trackerhead-bluetooth
fi

command -v rfkill >/dev/null && rfkill unblock bluetooth || true
# The box's own Wi-Fi gives out addresses with dnsmasq. Raspberry Pi OS Lite has both.
if command -v nmcli >/dev/null && ! command -v dnsmasq >/dev/null; then
    apt-get install -y -q dnsmasq-base || true
fi
command -v nmcli >/dev/null && command -v dnsmasq >/dev/null ||
    echo "NOTE: NetworkManager or dnsmasq is missing, so the box can't make its own Wi-Fi."
systemctl daemon-reload
systemctl enable --quiet bluetooth trackerhead trackerhead-web trackerhead-save
systemctl restart trackerhead trackerhead-web trackerhead-save
sync
echo "Protecting the card against power cuts..."
state=$(sh $lib/protect.sh first) ||
    echo "NOTE: the card isn't protected, so switch the box off before you pull the power."
echo "Installed version $(/usr/local/bin/trackerhead-box --version)."
[ -t 1 ] || exit 0 # an update from the page: no password in the log
echo
echo "Settings page:  http://$(hostname).local"
echo "Its password:   $(cat /etc/trackerhead-password)"
echo "(Also the password of the Wi-Fi network TrackerHead, which the box makes"
echo "when it finds no network it knows. Write it down.)"
echo
[ "${state:-off}" = "off" ] ||
    echo "After the restart the card is protected and you can pull the power at any time."
echo "The first time, restart the Pi now: sudo reboot"
