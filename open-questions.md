# Open questions and risks (verify on hardware)

1. UNVERIFIED: Pollux Pro Bluetooth mode, Classic or BLE, and its HID report format
   (6KRO boot report vs NKRO). Log raw reports and the descriptor first.
2. UNVERIFIED: exact Tracker MIDI input electrical needs; confirm 10 ohm / 33 ohm
   values at 3.3 V. Type B is based on Polyend forum posts; test with the real unit.
   Also confirm whether it is Type B on both the Tracker and any Tracker Mini variant.
3. Value schemes for typing and relative encoder CCs must be agreed with the Tracker
   firmware before they are fixed here.
4. Does the Tracker run normally on a power-only USB-C feed, and does it behave with
   VBUS always present while the laptop is unplugged?
5. USB isolator: confirm 480 Mbps operation with the Tracker; use a module first.
6. Ground loops and noise: test with headphones and speakers early. Power bank test
   first, then the intended supply.
7. Keyboard sleep and wake, reconnect time, and behaviour when it is also paired to
   another device (Bluetooth slots).
8. Total current budget on the 5 V rail with the Tracker attached.
9. Which Tracker firmware source to adapt, and how it is built and flashed. Confirm
   the base and its licence before the CC mapping work starts.
10. PCB: ESP32 as a module soldered to the board (e.g. ESP32-WROOM-32E) or a dev board
   on headers. A bare module needs a USB-serial chip, auto-reset and antenna keep-out.
11. PCB: connector parts (USB-C, 3.5 mm TRS, DIN, 1/4" jacks) chosen so they line up
   with the Tracker's ports for the direct plug-in enclosure. Measure the real unit.
12. PCB: fab house and assembly (hand solder vs. PCBA) decide footprints and part sizes.
