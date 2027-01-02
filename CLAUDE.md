# CLAUDE.md

## Project
ESP32 companion box for a Polyend Tracker. See README.md for the overview, build-phases.md for the phases,
firmware-plan.md for design, hardware.md for wiring, open-questions.md for risks,
pcb.md for the custom PCB (KiCad), pi-box.md for the separate Raspberry Pi prototype
(its software, setup steps and test status: pi-box/README.md).
When work on this project is picked up again, remind the user of the ESP32-S31 idea (end of pi-box.md).

## Hardware target (the ESP32 box; the Pi prototype is in pi-box.md)
- Original ESP32 (e.g. ESP32-WROOM-32 dev board). NOT S3 or C3: the original is
  needed because the keyboard may use Classic Bluetooth (BT 3.0) or BLE (BT 5.0).
- Keyboard: Redragon Pollux Pro (K628 Pro), 75%, modes: wired, 2.4 GHz, Bluetooth.
  Use Bluetooth mode. 2.4 GHz dongle mode will not work.
- MIDI out: UART2, 31250 baud 8N1, TX GPIO17, RX GPIO16. 3.3 V TRS Type B to the Tracker.

## Pi box software (pi-box/)
- One C program; typing is compiled from firmware/main (key_map, key_typing), so both boxes
  send the same. Don't copy those files.
- Three modes that never mix: Tracker Cycles (typing and relative knobs), CE303 / Polix 303 (the same
  knobs, no typing; the Tracker does push to learn) and CE (absolute CCs in banks, no typing); see knobs.h. CE's CC numbers come from CE's source.
- The settings page (install/trackerhead-web, Python's standard library only) is a separate program, so
  it can't hold up typing. All of it is behind the password: whoever gets in can replace the software.
- The card is read-only while the box runs (install/protect.sh). A file that must survive a restart has to be
  in the list in install/trackerhead-save, also every new one that install.sh installs.
- src/tracker_link.* and tracker-cycles' tidal/editor/box_link.* share their messages: change both or neither.
- Encoder hardware stays behind encoder_driver.h. The M5Stack unit needs a STOP between
  writing a register and reading it, and one counter per read (see encoder_m5stack.c).
- Tests: `make -C pi-box test` and `make -C firmware/test`.

## Rules
- Start with Phase 2 in build-phases.md unless told otherwise. Do not build later phases early.
- Framework: prefer ESP-IDF (esp_hid_host example supports Classic and BLE HID host).
  If the user prefers Arduino, use NimBLE-Arduino for BLE only and say Classic is lost.
- Keep modules separate: hid_input, key_map, midi_out, midi_in, encoders. One output
  queue serialises all MIDI so messages never interleave.
- No running status on output. Always send full 3-byte messages.
- Typing goes on MIDI channel 16 so other controllers cannot type into patterns.
- Send MIDI on key press only. Implement key auto-repeat in firmware (the keyboard
  does not repeat; the host does). Defaults: 400 ms delay, 30 ms interval, configurable.
- Anything marked UNVERIFIED in open-questions.md must be tested on hardware, not assumed.
- Ask the user before changing the CC numbers or value scheme; the Tracker firmware
  must match.
- The receiving Tracker firmware is adapted in its own repo, early, to pin down the CC
  mapping. Claude may help with it there when asked, but never edits it from this repo.
- The CC mapping in firmware-plan.md is the single source of truth for both sides.
  Do not mark it final until the adapted Tracker firmware has been tested with it.
- PCB work uses KiCad (version per pcb.md). Keep the project under pcb/ in this repo.
  Schematic first, from circuits proven on the prototype; layout only after that.
  KiCad files are text (S-expressions): prefer edits through KiCad itself, and never
  hand-edit footprints or the board file without telling the user. Run ERC and DRC
  and report the results after any change.
