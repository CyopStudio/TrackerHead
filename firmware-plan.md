# Firmware plan

## Data flow
Keyboard (BT HID) -> parse report -> key events -> key_map -> MIDI message ->
output queue -> UART2 TX -> Tracker.
Encoders (I2C) and TRS MIDI in (UART2 RX) feed the same output queue.

## CC mapping (typing FINAL, encoders not defined yet)
This section is the single source of truth for the CC numbers and values used by both
the ESP32 and the adapted Tracker firmware. Status: the typing
protocol is FINAL: tested on 2026-12-27 with Tracker Cycles (tracker-cycles PR 4) on a
Tracker. A new CC, such as the encoders', stays DRAFT until the Tracker firmware has been
tested receiving it. Record changes here with a date.

## Typing protocol (FINAL, part of the CC mapping)
- Channel 16.
- CC 20: character. Value = ASCII code, 0-127. Shift and Caps resolved on the ESP32,
  so the value is the final character (e.g. Shift+2 -> '@' = 64).
  Controls: Backspace 8, Tab 9, Enter 13, Esc 27, Delete 127.
- CC 21: navigation and function keys (not text). Values:
  1 Up, 2 Down, 3 Left, 4 Right, 5 Home, 6 End, 7 PageUp, 8 PageDown,
  9 Insert (added 2026-12-29), 16-27 F1-F12.
  Numpad with Num Lock off (FINAL, tried on the Tracker 2026-12-29): 32-41 = 0-9, 42 `.`, 43 `/`, 44 `*`,
  45 `-`, 46 `+`. With Num Lock on these keys send CC 20 characters, except with Ctrl
  or Alt held. Its Enter is always CC 20 = 13.
  Num Lock itself sends nothing: the ESP32 keeps its state (off at start) and sets the
  keyboard's light, which goes out again if the host doesn't answer.
- CC 22: modifier state bitmask (optional, for shortcuts). 1 Ctrl, 2 Alt, 4 Meta,
  8 Shift (added 2026-12-29; the characters still arrive with Shift resolved).
  Send when it changes. Ctrl+letter is also expressible as ASCII 1-26; note that
  Ctrl+H, Ctrl+I, Ctrl+M collide with Backspace, Tab, Enter (same as terminals).
- Keys outside ASCII are ignored.
- Receiver must act on every CC message, not only value changes (repeated letters).
- As implemented (2026-12-27): Ctrl / Alt / Meta go out as CC 22 before the
  key, and the key keeps its plain character (Ctrl+C = CC 22 value 1, then CC 20 value
  99), so nothing collides with Backspace, Tab or Enter. The media keys send nothing.
- 2026-12-29 (agreed with the user): Insert and Shift added, so Shift+arrow can select.
  Older Tracker firmware ignores both. Shift is FINAL (Shift+arrows tried on the
  Tracker 2026-12-29); Insert is DRAFT until tried; the rest stays FINAL.
- Auto-repeat covers text, Backspace, Delete, Tab, the navigation keys and the numpad's + and -. Enter, Esc, Insert,
  F keys and anything with Ctrl / Alt / Meta held do not repeat. Shift doesn't stop a
  held key from repeating.

## Keyboard input
- Parse HID input reports; detect presses by diffing against the previous report.
- Standard boot report: byte 0 modifiers, byte 1 reserved, bytes 2-7 keycodes.
- The Pollux Pro (BLE) uses report IDs: 1 = modifiers + 5 keys, 2 = NKRO bitmap. The
  firmware reads the layout from the descriptor, so other keyboards should work too.
- HID usage to ASCII tables: unshifted and shifted, US layout first.
- Handle pairing, bonding to NVS, auto-reconnect after power cycle or keyboard sleep.

## MIDI out
- UART2 at 31250 baud, TX GPIO17. Full 3-byte messages. Single FreeRTOS queue,
  single sender task.

## MIDI in merge (Phase 3)
- Parse RX stream into whole messages (handle running status on input).
- Pass clock, start, stop, continue (real-time bytes) immediately, between messages.
- Everything else goes through the shared output queue.
- Why it matters (2026-12-30): the keyboard receiver takes the Tracker's only MIDI in,
  and Tracker Cycles 1.2 is getting MIDI clock sync. The merge is how an outside clock
  and typing can be used together on MIDI in. Until it is built, the clock goes over USB
  MIDI.
- Real-time bytes must overtake queued messages. A 3-byte message already being sent
  takes about 1 ms at 31250 baud, so typing can delay a clock tick by up to about 1 ms
  (calculated, not measured).
- Also an option for the standalone keyboard receiver (the Phase 2 prototype), not only
  the full box: the same firmware plus the input circuit and parts list in hardware.md,
  "TRS MIDI in". Nothing is built yet and the circuit is UNTESTED.

## Encoders (Phase 4)
- 8 encoders, each A, B, push switch, on two MCP23017 (0x20, 0x21).
- Interrupt driven via INT pins on GPIO26 and GPIO27; read both ports on interrupt.
- Output relative CCs (proposal: 64 = no change, 65+ = clockwise steps, 63- = counter).
  Alternative: two's-complement style. Confirm with the user.
- Push switch: CC 127 / 0 on its own CC numbers.

## Tracker firmware adaptation (parallel to Phases 0-2)
- Goal: the Tracker reacts to the typing CCs early, so the mapping is proven from the
  receiving end before the ESP32 side is built around it.
- Step 1: Tracker logs or displays incoming channel-16 CCs.
- Step 2: CC 20 characters land in the text or pattern entry it will be used for;
  CC 21 navigation moves the cursor.
- Step 3: reserve and test the encoder CC numbers and relative value scheme.
- Drive it from a laptop MIDI tool first; the ESP32 is not needed for this track.

## Testing
- Phase 0: serial log of raw HID reports and a reconnect test (power-cycle both sides,
  keyboard sleep and wake).
- Phase 1/2: verify messages with a USB MIDI interface and a monitor app if the
  Tracker is not at hand.
