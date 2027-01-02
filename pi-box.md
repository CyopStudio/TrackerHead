# Pi box: the new first prototype

Status: PLAN (2027-01-01). Nothing here has been built or tested on hardware. Parts are
ordered, but the exact ones aren't recorded here yet: check every pinout and size
against the real part.

A separate box next to the Tracker, joined to it by one USB cable. It has a Bluetooth
keyboard, 8 encoders and wireless access to the SD card. It has no audio or MIDI jacks, so
there are no sockets to line up with the Tracker's and less strain on them.

The software is written (typing, encoders, Bluetooth MIDI controllers, modes for CE303 / Polix 303 and for Tracker CE, a
settings page over Wi-Fi, and a section in Tracker Cycles' Config menu), but not tried on a real Pi: setup steps and what has been tested are in [pi-box/README.md](pi-box/README.md).

This sits alongside the ESP32 plan ([build-phases.md](build-phases.md),
[hardware.md](hardware.md)) and doesn't replace it. The ESP32 keyboard receiver works and
stays as it is.

## How it fits together

```
 USB-C power in --> Raspberry Pi Zero 2 W --USB data + 5 V--> Tracker
                      |            |
                      | I2C        | Bluetooth / Wi-Fi
                 8 encoders     keyboard, phone, computer
```

- The Pi is the USB host and the Tracker is the device. Typing and encoders go over USB MIDI.
- The Pi also passes 5 V on to the Tracker, so one supply runs both.
- The original ESP32 in the keyboard receiver has no USB host, which is why this version uses a Pi.

## Parts

| Part | Notes |
| :--- | :--- |
| Raspberry Pi Zero 2 W, no header | wires are soldered straight to the board |
| microSD card | the Pi's own system, not the Tracker's card |
| Panel-mount USB-C socket lead | power in |
| Panel-mount USB-C socket lead | to the Tracker |
| Micro-USB OTG cable | cut, and joined to the Tracker lead |
| M5Stack 8-Encoder Unit (U153) | 128 x 24 x 25 mm, I2C address 0x41, encoders push too |
| Plastic box, about 150 x 80 x 50 mm | Hammond 1591D suggested |
| Foam tape, rubber grommet, rubber feet | |
| USB-C data cable | box to Tracker; a charge-only cable won't work |
| USB-C 5 V supply | size it after measuring the Pi and the Tracker together |

## Wiring (UNTESTED)

Pin numbers are the Pi's 40-pin header positions.

| From | To the Pi |
| :--- | :--- |
| Power lead, 5 V | pin 2 (5 V) |
| Power lead, ground | pin 6 (GND) |
| Encoder unit, red (5 V) | pin 4 (5 V) |
| Encoder unit, black (GND) | pin 9 (GND) |
| Encoder unit, yellow (SDA) | pin 3 (GPIO2, SDA) |
| Encoder unit, white (SCL) | pin 5 (GPIO3, SCL) |
| Tracker lead, through the OTG cable | the micro-USB **data** socket, marked USB |

Before connecting anything:

- **Identify wires with a meter, not by colour.** Cable colours vary, on the cut USB leads
  too.
- **Check the encoder unit's data voltage.** The Pi's pins take 3.3 V only. M5Stack's
  schematic text suggests the pull-ups go to 3.3 V, but this is UNVERIFIED. Power the unit
  from 5 V with yellow and white **not** connected to the Pi, then measure each to black.
  About 3.3 V is fine. If it is near 5 V, don't connect it without a level shifter.
- **Power the Pi from one place.** Once 5 V goes in at pin 2, leave the Pi's own micro-USB
  power socket empty. Pin 2 joins the 5 V rail directly, so check polarity first.
- **Test the Tracker lead before cutting.** If the leads plug together, check that the Pi
  sees the Tracker, then cut and solder.

## Enclosure

- The encoder unit is taped on top of the lid in its own case, with no slot to cut.
- Use foam tape, not glue, so it can come off later.
- Drill one small hole next to the unit's socket for its cable. Feed the bare end through
  before soldering, and fit a grommet.
- Leave room at the unit's socket for the plug and the bend in the cable.
- Height with the unit on top is about 75 mm (estimate).
- Keep metal away from the Pi's antenna. The box is plastic for that reason.

## Later swap: separate encoders

Two Adafruit quad encoder boards with Bourns PEC11R encoders can replace the M5Stack unit
on the same SDA and SCL pins. They run from **pin 1 (3.3 V)**, not pin 4, and each board
needs its own I2C address. The box software needs a second driver for them.

## Build order

Each step works on its own. Encoders are wanted in this version: add them any time after
step 1, once their Tracker side is agreed.

1. **Keyboard.** Pair it with the Pi and send the typing messages over USB MIDI.
2. **Power.** Run the Original Tracker from the box.
3. **SD card over Wi-Fi.** Turn on the Tracker's USB Storage Mode; the Pi mounts the card and
   shares it.
4. **Bluetooth MIDI.** Pass notes and clock between the Tracker and wireless gear.
5. **Bluetooth sound.** Send the Tracker's USB audio to a speaker or headphones. Expect a
   delay you can hear, so it is for listening, not for playing along.

## What the Tracker firmware needs

Changes are made in the tracker-cycles repo, not here.

- **Typing over USB.** Up to 1.2.0 Tracker Cycles reads the typing CCs from the MIDI jack
  only. [tracker-cycles PR 56](https://github.com/CyopStudio/tracker-cycles/pull/56) also
  reads them from USB, so this box needs that version. The messages stay the same as in
  [firmware-plan.md](firmware-plan.md).
- **Tracker CE** needs no changes: in CE mode the box sends the CCs that CE already listens to. CE
  can't be typed to.
- **CE303 and Polix 303** get push to learn, made in their own repos. The box sends them the encoder
  messages below; a push gives the knob what is selected on the Tracker.
- **Encoders in Tracker Cycles.** New messages. Proposal, DRAFT and not agreed: channel 16, CC 102-109 for
  turns (64 = no change, above = clockwise clicks, below = counter-clockwise), CC 110-117 for
  pushes (127 down, 0 up). The box sends clicks only and the Tracker holds the values. Both
  sides are written to this draft (pi-box/ here, PR 56 there). Once
  agreed and tested they go into firmware-plan.md, which stays the single source of truth.

## Limits known from the Tracker's code

- **Storage Mode is exclusive.** While it is on, the Original's USB port is only a disk: no
  typing, encoders, MIDI or sound over USB, and Tracker Cycles stops the music. It is switched
  on the Tracker (Config > USB > Storage).
- **Only one side may use the card at a time.** The Pi must finish writing and unmount before
  Storage Mode is switched off, or files can be damaged.
- **USB audio is output only** on the Original, and Tracker Cycles asks for a direct
  connection with no hub.

## To test (all UNVERIFIED)

1. Does the Tracker run from the box's 5 V, and how much current do the two need together?
   Check for low-voltage warnings on the Pi while the Tracker starts.
2. Does the Tracker appear on the Pi through the panel lead, the joined OTG cable and a USB-C
   cable, whichever way up the plug is?
3. Encoder unit: data voltage, clicks per step (one library's author sees 2 counts for most
   steps and 1 for some), and whether fast turns are missed. It has no interrupt wire, so the box
   software asks it about 100 times a second. Its chip can make the Pi wait on I2C, which the
   Pi handles badly: see "When something doesn't work" in pi-box/README.md.
4. Keyboard: pairing, reconnecting, and delay over Bluetooth and USB.
5. Do Wi-Fi and Bluetooth work well at the same time inside the closed box? They share one
   radio. Also while the box has its own Wi-Fi on, and does that start on Raspberry Pi OS?
6. How long does it take from power on to typing?
7. Pulling the power: from box software 0.4.0 the Pi's card is read-only, so that should be safe. Does
   it start that way on Raspberry Pi OS, and are settings, pairings and updates still there after
   pulling the plug?
8. Storage Mode: can the Pi mount, copy and unmount cleanly, and does typing come back after?

## Later option: ESP32-S31

Paul wants this raised again whenever work on TrackerHead is picked up.

The ESP32-S31 is a candidate to replace the Pi: USB host, Classic Bluetooth, Bluetooth LE and
Wi-Fi on one chip. It should start faster and need no shutdown. Espressif lists development
boards for it. Before choosing it, check UK stock, and that its software supports USB host
for MIDI, audio and storage as well as Classic Bluetooth.

## Sources

- [M5Stack 8-Encoder Unit](https://docs.m5stack.com/en/unit/8EnCoder): size, address, 5 V
  input, wire colours
- [M5ROTATE8 library](https://github.com/RobTillaart/M5ROTATE8): counts per step, polling
- [ESP32-S31](https://www.espressif.com/en/products/socs/esp32-s31) and its
  [boards](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp32-s31-function-coreboard-1/user_guide.html)
- Tracker Cycles: platforms/mk66/source/UsbImpl.cpp (Storage Mode), CHANGELOG.md (USB audio
  and storage), docs/tidal_typing.md (typing)
