#!/bin/sh
# Installs the update that the settings page has unpacked in $1. Goes back to the
# version before if the new one doesn't run.
lib=/usr/local/lib/trackerhead
result=/var/lib/trackerhead/update-result

page_answers() {
    python3 -I -c '
import sys, urllib.request, urllib.error
try:
    urllib.request.urlopen("http://127.0.0.1/", timeout=5)
except urllib.error.HTTPError as error:
    sys.exit(error.code != 401)  # it asks for the password' 2>/dev/null
}

never_restarted() {
    [ "$(systemctl show -P NRestarts "$1")" = 0 ] && systemctl is-active --quiet "$1"
}

runs() {
    for _ in $(seq 20); do
        sleep 2
        if [ -f /run/trackerhead/status ] && page_answers; then
            sleep 6 # and keeps running
            never_restarted trackerhead && never_restarted trackerhead-web
            return
        fi
    done
    return 1
}

# With a protected card the new version is only in memory until it has proved itself.
updating=/run/trackerhead-updating
touch $updating
trap 'rm -f $updating' EXIT
save() {
    rm -f $updating
    [ ! -x $lib/trackerhead-save ] || $lib/trackerhead-save --now
}

rm -rf "$lib/before"
cp -a "$lib/bundle" "$lib/before"
if sh "$1/install.sh" && runs; then
    if save; then
        echo "Updated to $(/usr/local/bin/trackerhead-box --version)." >"$result"
    else
        echo "The update runs, but can't be put on the card. It's gone after a restart." >"$result"
    fi
else
    echo "the update doesn't run, going back"
    if sh "$lib/before/install.sh" && runs; then
        save
        echo "The update didn't work. The box is back on $(/usr/local/bin/trackerhead-box --version)." >"$result"
    else
        echo "The update didn't work, and the version before doesn't start either." >"$result"
    fi
fi
rm -rf "$1"
sync
