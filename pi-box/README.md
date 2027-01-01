# Box software for the Raspberry Pi Zero 2 W

A Bluetooth keyboard types into the Tracker, and eight encoders turn numbers in the code,
all over one USB cable. It starts by itself when the Pi gets power. The plan for the box,
its parts and wiring is in [../pi-box.md](../pi-box.md).

**Status (2027-01-01): not tried on any real hardware yet**, see "What has been tested".

## What you need

- The Pi, a microSD card (8 GB or more) and a card reader for the PC
- A 2.4 GHz Wi-Fi network: the Pi Zero 2 W doesn't see 5 GHz ones
- A Tracker with Tracker Cycles that takes typing and encoders over USB
  ([tracker-cycles PR 56](https://github.com/CyopStudio/tracker-cycles/pull/56)).
  Older versions only listen to the MIDI jack.
- `trackerhead-box-<version>.zip`, this software

## 1. Write the card (Windows)

1. Install [Raspberry Pi Imager](https://www.raspberrypi.com/software/) and start it.
2. **Device:** Raspberry Pi Zero 2 W.
3. **OS:** Raspberry Pi OS (other), then **Raspberry Pi OS Lite (64-bit)**. Lite has no
   desktop, which the box doesn't need. It must be the 64-bit one.
4. **Storage:** the microSD card. Everything on it will be erased.
5. **Customisation:**
   - Hostname: `trackerhead`
   - Localisation: your city
   - User: a name and a password of your choice. Write them down.
   - Wi-Fi: your network's name and password
   - Remote access: turn on **Enable SSH**, with password
6. **Write**, and wait until it has finished checking.

## 2. Put the software on the card

1. Take the card out and put it back in. A drive called **bootfs** appears. If Windows
   offers to format another drive, choose **Cancel**.
2. Right-click the zip, **Extract All**. Copy the folder `trackerhead` that is inside onto
   the **bootfs** drive, next to the files already there.
3. Eject the drive, then move the card to the Pi.

## 3. Install it

1. Power the Pi through its socket marked **PWR**. The first start takes a few minutes.
   (Once the box is wired, power comes in at the pins instead. Never use both.)
2. On the PC, open **Terminal** (or PowerShell) and type this, with your user name:

       ssh yourname@trackerhead.local

   Answer `yes` to the question, then type your password (nothing shows while you type).
   If the name isn't found, wait a minute, or use the Pi's number from your router's
   list: `ssh yourname@192.168.1.23`.
3. Then:

       sudo sh /boot/firmware/trackerhead/install.sh
       sudo reboot

That was the last time you need the PC. To update later, copy a new `trackerhead` folder to
the card the same way and run `install.sh` again. Your settings are kept.

## 4. Use it

1. Connect the Tracker to the Pi's **data** socket, marked **USB**.
2. Put the keyboard in Bluetooth pairing mode. The box takes the first keyboard it finds, so
   keep other ones out of pairing mode. After that it reconnects by itself.
3. Type.

The small light next to the encoder unit's switch tells how it is going:

| Light | |
| :--- | :--- |
| red | no Tracker on the USB cable |
| blinking blue | searching: put the keyboard in pairing mode |
| blue | the keyboard is known, but off or asleep |
| green | ready |
| off | the program isn't running |

**Before pulling the power**, switch the Pi off with `sudo poweroff` over SSH when you can.
Pulling the plug can damage the files on its card.

## When something doesn't work

Over SSH:

| | |
| :--- | :--- |
| `sudo trackerhead status` | what is connected, and the last messages |
| `sudo trackerhead test` | types "test" on the Tracker, without a keyboard |
| `sudo trackerhead forget` | forgets the keyboard and searches for a new one |
| `sudo trackerhead log` | follows the messages |

Settings are in `/etc/trackerhead.conf` (`sudo nano /etc/trackerhead.conf`, then
`sudo trackerhead restart`): key repeat, which way the knobs turn, and `log_midi = 1` to see
every message that is sent.

- **The knobs jump or miss steps:** the Pi's I2C has a known fault with chips that make it
  wait, as the encoder unit's may. Each change is read twice because of that. If it still
  happens, let the Pi make the signals in software: in `/boot/firmware/config.txt` put
  `dtoverlay=i2c-gpio,bus=3,i2c_gpio_sda=2,i2c_gpio_scl=3` in place of
  `dtparam=i2c_arm=on`, set `i2c_device = /dev/i2c-3` and restart the Pi.
- **Voltage:** `throttled=0x0` at the end of `status` is good. Anything else means that
  the supply was too weak at some point.

## Messages

Typing is the FINAL protocol in [../firmware-plan.md](../firmware-plan.md); the code that
makes it is the ESP32 box's own (`key_map.c`, `key_typing.c` in ../firmware/main). The
encoders send the DRAFT in [../pi-box.md](../pi-box.md): channel 16, CC 102-109 = 64 + clicks,
CC 110-117 = 127 pushed, 0 let go.

## Code

One program in C, one thread, no libraries beyond what Raspberry Pi OS Lite has.

- `bluetooth`, `bluetooth_pick` pairs and reconnects, by asking Linux's Bluetooth service
- `keyboard`, `evdev_keys` reads the keys from Linux and keeps them from its login screen
- `encoders` turns totals into clicks and pushes
- `encoder_m5stack` the only file that knows the M5Stack unit. For other encoders write
  another `encoder_driver_t` (encoder_driver.h) and add it to `encoders_driver()`.
- `midi_out` finds the Tracker and sends
- `install/` what goes on the card next to the program

`make test` runs the tests without hardware, `make bundle` makes the zip (see the Makefile).

## What has been tested

On 2027-01-01, in an emulated 64-bit ARM computer running Ubuntu 25.10 (Linux 6.17,
BlueZ 5.83), with the program from the zip and everything set up by `install.sh`:

- a pretend Pollux Pro on a pretend Bluetooth LE radio, with the real keyboard's report
  layout: found, paired, typing (both kinds of report), shortcuts, key repeat (400 ms, then
  every 30 ms), Num light, back by itself after it was gone, forgotten and paired again
- a pretend Tracker on a pretend USB port, through Linux's own USB MIDI driver: found, got
  every message, unplugged and plugged in again
- the keyboard's power key doesn't switch the computer off
- the program starts by itself after a restart

The encoder code has only been tested on a PC, against a copy of the unit's behaviour
written from [M5Stack's firmware source](https://github.com/m5stack/M5Unit-8Encoder-Internal-FW).

**UNVERIFIED, needs the hardware:** everything in "To test" in ../pi-box.md, Raspberry Pi OS
itself (the installer, its Bluetooth, the steps above), the encoder unit on the Pi's I2C,
which way the knobs turn, counts per click, a Classic Bluetooth keyboard, and the real
Tracker on the cable.
