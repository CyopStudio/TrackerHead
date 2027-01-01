# Open questions and risks (verify on hardware)

1. ANSWERED (2026-12-27, real keyboard): the Pollux Pro pairs over BLE as "BT5.0
   Keyboard". Keys come in report 1 (modifiers + 5 keys), with a key bitmap in report 2.
   It can send "01" (rollover) reports with no key held; the firmware ignores them.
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
11. PCB: connector parts (USB-C, 3.5 mm TRS, DIN, four 1/4" jacks) chosen so they line up
   with the Tracker's ports for the direct plug-in enclosure. Measure the real unit.
12. PCB: fab house and assembly (hand solder vs. PCBA) decide footprints and part sizes.
13. CC 20-22 are already used by the Tracker firmware: with "CC in" switched on, they set
   the volume envelope type, attack and decay of the last used instrument (CE and Tracker
   Cycles, SampleInstrumentParamsCC in instrumentEditor.h). "CC in" is off by default.
   The receiver has to take channel 16 before that code sees it, or the numbers change.
14. Shift+arrow can't be told from the arrow alone (firmware-plan.md). Tracker Cycles
   uses Ctrl+arrow in its place. RESOLVED 2026-12-29: Shift is 8 in CC 22 and Insert
   is 9 on CC 21; both still to be tried on a Tracker.
15. The firmware in firmware/ runs on an ESP32 (AZ-Delivery 38-pin) and types from the
   Pollux Pro (2026-12-27, seen in the serial log), Shift, F1 and Ctrl+C included. Its MIDI reaches
   the Tracker ("CC in" test, same day). The receiver is tracker-cycles PR 4
   (docs/tidal_typing.md there). Typing on a Tracker works (Paul,
   2026-12-27). It reconnects straight away after switching the
   ESP32 off and on (Paul, same day). UNVERIFIED: a keyboard that uses Classic Bluetooth.
16. UNVERIFIED: is the Tracker's Line In stereo? Sources disagree. Polyend's product page
   (polyend.com/tracker) says "Mono Line In". Its manual has a "Line In Channel" setting
   (stereo, mono left, mono right), the Sound On Sound review says stereo, and the
   Tracker Cycles code handles separate left and right inputs. Test before wiring two
   In jacks: play a different sound on tip and ring of a 3.5 mm plug and listen to each
   side of the output. If it is mono, use one In jack, or sum L and R with resistors.
17. UNVERIFIED: audio in on 1/4" jacks. Check left and right, the level Line In takes
   before clipping, hum with In and Out connected to the same mixer, and crosstalk
   between the In and Out wiring.
18. UNVERIFIED: the MIDI in merge (Phase 3). The H11L1 input circuit has not been built.
   Check that it receives cleanly at 3.3 V, with Type A and Type B gear (A/B switch), and that a MIDI clock stays steady at the
   Tracker while typing fast and while a key repeats.
19. UNVERIFIED: everything about the Raspberry Pi box. Its own list is in
   [pi-box.md](pi-box.md), "To test".
