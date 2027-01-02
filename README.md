# TrackerHead

![Concept render of the TrackerHead, a black box with eight knobs, as wide as the Tracker it is plugged into](images/concept-banner.jpg)

*Concept render. The full box hasn't been built yet.*

TrackerHead is an add-on box for the Polyend Tracker, built around an ESP32. It lets you
type on the Tracker with a Bluetooth keyboard, and will add knobs and more connections.

## Where it stands

**Working now, as a prototype:** a Bluetooth keyboard paired with an ESP32 board, which
plugs into the Tracker's MIDI in. It works with
[Tracker Cycles](https://github.com/CyopStudio/tracker-cycles) 1.1.0, a live-coding
firmware for the original Tracker. It has been tested with one keyboard so far, the
Redragon Pollux Pro.

**Next prototype:** a separate box built around a Raspberry Pi Zero 2 W, joined to the Tracker
by one USB cable, with 8 encoders on top. The box isn't built yet: see
[pi-box.md](pi-box.md). Its software is ready to try: see [pi-box/README.md](pi-box/README.md).

**Planned for the full box:**

- 8 encoders
- MIDI in, merged with the keyboard
- MIDI thru on DIN and 3.5 mm sockets
- stereo audio in and stereo audio out, each on two 1/4" sockets
- USB-C power, with a separate isolated USB connection for a computer
- a custom circuit board, in a black case as wide as the Tracker that plugs straight into it

![Concept render of the back of the box, with audio out, audio in, MIDI in, MIDI thru, USB data and 5 V sockets](images/concept-rear-ports.jpg)

![Concept render of the box above the Tracker, showing the plugs that go into its rear sockets](images/concept-plugs-in.jpg)

*Concept renders. The size and socket positions are guesses until they are measured on a
real Tracker.*

## Build the keyboard receiver

You need an original ESP32 board (not an S3 or C3), a 3.5 mm stereo socket and three
resistors.

1. Wire it up: [hardware.md](hardware.md), "Phase 1-2 prototype".
2. Build and flash the firmware, then pair a keyboard: [firmware/README.md](firmware/README.md).
3. See what each key does:
   [typing in Tracker Cycles](https://github.com/CyopStudio/tracker-cycles/blob/main/docs/tidal_typing.md).

## Design notes

- [Build phases](build-phases.md)
- [Pi box, the new first prototype](pi-box.md)
- [Firmware plan and MIDI messages](firmware-plan.md)
- [Hardware and wiring](hardware.md)
- [Circuit board plan](pcb.md)
- [Open questions](open-questions.md)

TrackerHead is an independent project, not made or endorsed by Polyend.
