# Box software for the Raspberry Pi Zero 2 W

Bluetooth MIDI controllers play the Tracker. For Tracker Cycles: a Bluetooth keyboard types into the Tracker, and eight encoders turn
numbers in the code. For CE303, Polix 303 and Tracker CE: the encoders turn
their settings. All over one USB
cable. It starts by itself when the Pi gets power, and has a web page for its settings. The plan for the box,
its parts and wiring is in [../pi-box.md](../pi-box.md).

**Status (2027-01-02): not tried on any real hardware yet**, see "What has been tested".

## What you need

- The Pi, a microSD card (8 GB or more) and a card reader for the PC
- A 2.4 GHz Wi-Fi network: the Pi Zero 2 W doesn't see 5 GHz ones
- A Tracker, with one of:
  - Tracker CE as it is, or a CE303 or Polix 303 with push to learn, for the knobs only
  - Tracker Cycles that takes typing and encoders over USB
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

4. At the end it shows the **password of the settings page**. Write it down, then:

       sudo reboot

   That restart also protects the card, so that the box can simply be unplugged (see
   "Unplugging it"). For this the installer gets one small package from the internet.

That was the last time the card has to come out. Everything else is on the settings page.

## 4. Use it

1. Connect the Tracker to the Pi's **data** socket, marked **USB**.
2. Put the keyboard in Bluetooth pairing mode. The box takes the first keyboard it finds, so
   keep other ones out of pairing mode. After that it reconnects by itself.
3. Type.

### The settings page

Open **http://trackerhead.local** on a phone or computer that is on the same Wi-Fi as the box.
It asks for a name (anything) and the password from the installation. On the page:

- what is connected
- what is on the Tracker, and for Tracker CE: the MIDI channel and what each knob does
- another keyboard, key repeat, the direction of the knobs
- Bluetooth MIDI controllers: add one, forget all
- the Wi-Fi network
- **updates**: choose the new zip and it is installed. If the new version doesn't run, the
  box goes back to the one before.
- whether the card is protected, restarting and switching off

The page isn't encrypted, so use it on your own network and not on a public one.

**The box's own Wi-Fi.** If the box finds no network it knows within a minute after starting, it
makes one called **TrackerHead**, with the same password as the page. Join it and open
http://10.42.0.1 (your phone may warn that there is no internet: stay connected). It is for
setting up, such as choosing another network. It goes off after ten minutes without the page
open, because the Pi has a single radio for Wi-Fi and Bluetooth and the keyboard needs it. To
get it back, restart the box.

Wi-Fi can also be switched off and on in the Tracker's menu (below). **To get it back without the
Tracker:** push any knob, hold it, and give the box its power. Let go when all the lights
flash white.

### From the Tracker: Config, TrackerHead

With Tracker Cycles on the Original Tracker (not yet in a release), its Config menu has a section
**TrackerHead**: what is connected, pairing another keyboard, adding MIDI controllers, Wi-Fi
on or off, and switching the box off. The keyboard and the knobs work without Wi-Fi.

### Bluetooth MIDI controllers

Up to three can be connected at the same time as the keyboard. Put the controller in pairing mode,
then choose **Add a controller** on the page, or **Pair a controller** in the Tracker's menu. It
comes back by itself after that. Only Bluetooth **LE MIDI** ones work, which nearly all are.

Notes, CCs, bends and clock go to the Tracker as they are:

- **Tracker CE** takes notes and CCs. Set Config, MIDI, notes in and CC in to USB.
- **Tracker Cycles** writes notes into the code: with the cursor inside the `"..."` of `n`, `note` or `up`, each
  key adds its name (`c5 e5 g5`), and keys held together a chord (`[c5, e5, g5]`). Elsewhere notes do nothing. CCs
  need Config, MIDI, CC in on USB.
- CC 20-22 and 102-117 on channel 16 are the box's own (typing and knobs), so the box drops those
  from a controller, except in CE mode.

### Unplugging it

With the card protected you can pull the power at any time, and everything starts again together
when it comes back. The card is read-only then. Whatever the system writes goes to memory and is
forgotten. Only these are put on the card, within about five seconds of a change:

- the settings, and the page's password
- paired keyboards and controllers
- Wi-Fi networks
- updates, once the new version has proved that it runs

So **wait ten seconds after a change or a pairing**, and during an update until the page says it's
done. Cutting the power earlier only loses that change.

For any other change to the system, such as its own updates: `sudo trackerhead protect off`,
`sudo reboot`, make the change, `sudo trackerhead protect on`, `sudo reboot`. In between, and
if the page says that the card isn't protected, switch the box off before you pull the power.

If the box ever doesn't start with the card protected: put the card in a PC, open `cmdline.txt` on the
bootfs drive, and add a space and `overlayroot=disabled` at the end of its only line.

### The lights

The small light next to the encoder unit's switch tells how it is going:

| Light | |
| :--- | :--- |
| red | no Tracker on the USB cable |
| blinking blue | searching: put the keyboard in pairing mode |
| blue | the keyboard is known, but off or asleep |
| green | ready (without Tracker Cycles: the Tracker is there, no keyboard needed) |
| off | the program isn't running |

With Tracker CE, one of the eight lights at the knobs is lit too: that of the chosen bank.

### With CE303 and Polix 303

Choose **CE303 or Polix 303** on the settings page. It needs a version of them that has push to
learn; nothing has to be set on the Tracker.

- Knobs 1 to 8 begin as **cutoff, resonance, env mod, decay, accent, drive, reverb, delay**.
- **Push to learn:** select anything on the Tracker and push a knob. From then on the knob turns that.
- Turn a knob while it is pushed for fine steps.
- Hold a knob for about a second, without turning, to get its first setting back.

The Tracker holds the values, so nothing jumps. The keyboard does nothing in this mode.

### With Tracker CE

Choose **Tracker CE** on the settings page. On the Tracker: **Config, MIDI, CC in = USB**, and the
same channel as on the page (or All). Tracker CE needs no changes for this, and can't learn.

The eight knobs work in banks. **Push knob 1 for bank 1, knob 2 for bank 2** and so on:

| Bank | Knobs 1 to 8 | Changes |
| :--- | :--- | :--- |
| 1 Samples | volume, panning, tune, cutoff, resonance, overdrive, delay, reverb | the last used sample instrument |
| 2 Synths | macros 1 to 6, delay, reverb | the last used synth: Tracker Mini and Tracker+ |
| 3 Performance | effects 1 to 8 | only while the performance screen is open |
| 4 Mixer | volume of tracks 1 to 8 | always |

The page can change them and add four more.

- CE doesn't tell the box where its settings are, so a value can jump at the first click, and
  again after you choose another instrument.
- Turn faster for bigger steps.
- The keyboard does nothing in this mode: CE can't be typed to, and would take the typing
  messages for other settings.

## When something doesn't work

Over SSH:

| | |
| :--- | :--- |
| `sudo trackerhead status` | what is connected, and the last messages |
| `sudo trackerhead test` | types "test" on the Tracker, without a keyboard |
| `sudo trackerhead forget` | forgets the keyboard and searches for a new one |
| `sudo trackerhead password` | shows the settings page's password. Put a new one behind it to change it |
| `sudo trackerhead protect` | whether the card is protected. With `on` or `off` behind it, changes that from the next restart |
| `sudo trackerhead log` | follows the messages |

The settings are in `/etc/trackerhead.conf` (`sudo nano /etc/trackerhead.conf`, then
`sudo trackerhead restart`). `log_midi = 1`, to see every message that is sent, is only there.
To see what the settings page does: `sudo journalctl -u trackerhead-web`. With a protected card
the messages start again with each start.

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

With CE303 and Polix 303 the knobs send the same as with Tracker Cycles, agreed on 2027-01-01. The
Tracker takes channel 16, CC 102-117 before CE's own CCs, and keeps the assignments and values.

In CE mode the knobs send values 0-127 on CE's own CC numbers, on the chosen channel. They come
from CE's source (`handleUSBControlChange` in mtMidi.cpp, `getControlChangeDelta` in
fIinstrEdit.cpp). CC 102-117 mean something else in each mode, so the box is always in one of
them, and types only in Tracker Cycles mode.

The Tracker's menu talks to the box in SysEx, both ways on the same cable. The messages are in
`src/tracker_link.h` and in tracker-cycles (docs/tidal_box.md): change both or neither.

## Code

The box program is in C, with one thread. The settings page is a separate program in Python, so
that it never holds up typing. Nothing beyond what Raspberry Pi OS Lite has.

- `bluetooth`, `bluetooth_pick` pairs and reconnects, by asking Linux's Bluetooth service
- `controllers`, `ble_midi` keep the MIDI controllers connected and pass on what they play
- `keyboard`, `evdev_keys` reads the keys from Linux and keeps them from its login screen
- `encoders` turns totals into clicks and pushes
- `knobs` turns those into messages, for Tracker Cycles or for CE
- `encoder_m5stack` the only file that knows the M5Stack unit. For other encoders write
  another `encoder_driver_t` (encoder_driver.h) and add it to `encoders_driver()`.
- `midi_out` finds the Tracker and sends
- `tracker_link` the talk with the Tracker's menu
- `install/protect.sh` makes the card read-only, with the system's own overlayroot (what
  raspi-config uses too). `install/trackerhead-save` puts what must stay on it: its list of files is at the top
- `install/trackerhead-web`, `install/page.html` the settings page, updates and the box's own Wi-Fi
- `install/` also has the rest of what goes on the card next to the program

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

And for 0.2.0, the settings page, in the same emulated computer:

- installed over 0.1.0 with the settings kept
- an update from the page, and two broken ones (a damaged program, a page that doesn't
  start): the box went back by itself
- the box's own Wi-Fi, with NetworkManager and pretend radios: it came up after a minute
  without a network, a pretend phone joined, got an address and opened the page. From there,
  a network with a wrong password (the box came back with its own) and with the right one
- CE mode chosen on the page: nothing typed is sent, also after a restart

And for 0.4.0, on 2027-01-02:

- the protected card: it starts read-only, a pairing, the settings and an update from the page are still there
  after the power was cut. In 19 more cuts while settings and pairings kept changing (one of them in the middle of
  writing), the card's file system was whole and every file was the old or the new one. A real card that loses
  power while it writes may behave worse than the emulated one. The box started
  again from the card that was cut in the middle, and keyboard and controller reconnected
- a pretend Bluetooth MIDI controller next to the pretend keyboard: added, playing while the keyboard
  types, its held note let go when it disappears, back by itself
- the questions and answers of the Tracker's menu, as SysEx over the pretend USB port, and both
  sides' code against each other on a PC. Wi-Fi off, on, and switching the box off, asked that way.
  Holding a knob at the start only ran on a PC

The encoder code has only been tested on a PC, against a copy of the unit's behaviour
written from [M5Stack's firmware source](https://github.com/m5stack/M5Unit-8Encoder-Internal-FW).
The CC numbers for CE were read in its source. Neither they nor push to learn have been tried on a
Tracker. 0.3.0 (the CE303 / Polix 303 mode) only ran on a PC, not in the emulated computer.

**UNVERIFIED, needs the hardware:** everything in "To test" in ../pi-box.md, Raspberry Pi OS
itself (the installer, its Bluetooth and Wi-Fi, the steps above), the encoder unit on the Pi's I2C,
which way the knobs turn, counts per click, a Classic Bluetooth keyboard, and the real
Tracker on the cable.
