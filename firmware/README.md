# TrackerHead firmware (Phases 0 to 2)

A Bluetooth keyboard types into the Tracker over MIDI. For the original ESP32
(ESP32-WROOM-32 dev board); Classic Bluetooth and BLE keyboards both work in principle.
Pairs with and types from the Redragon Pollux Pro; for what is still untested see
../open-questions.md.

## Using it
- Wiring: ../hardware.md, "Phase 1-2 prototype". MIDI out is GPIO17.
- First start: the LED (GPIO2) blinks fast while it searches. Put the keyboard in
  Bluetooth pairing mode. LED on = connected. The keyboard is remembered once a key has
  been pressed; after that it reconnects by itself (a short flash every 2 s = waiting).
- BOOT button: press = sends "test" over MIDI without a keyboard. Hold 3 s = forget the
  keyboard and search again.
- USB serial, 115200 baud: the report descriptor, every raw report and every MIDI message.

## Flashing a ready-made image
`trackerhead-<version>.bin` is one file for address 0x0:

    python -m esptool --chip esp32 write_flash 0x0 trackerhead-<version>.bin

or https://espressif.github.io/esptool-js/ in Chrome or Edge, flash address 0x0. This
also clears the remembered keyboard.

## Building
ESP-IDF 5.5 (built with 5.5.7):

    idf.py build
    idf.py -p PORT flash monitor

Settings (`idf.py menuconfig`, TrackerHead): repeat delay and interval, pins, report log.

## Code
- hid_scan      Bluetooth start-up, pairing, search
- hid_input     connects and reconnects the keyboard, turns reports into held keys
- hid_report    reads keys out of a report using the keyboard's own descriptor
- key_typing    presses, Caps Lock, modifiers, auto-repeat
- key_map       key to CC (the mapping in ../firmware-plan.md)
- midi_out      one queue and one task for all MIDI

hid_report, key_typing and key_map have host tests: `make -C test`.
