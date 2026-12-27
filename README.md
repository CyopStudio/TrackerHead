# Tracker Keyboard + Controller Expander (ESP32)

Concept: an ESP32 box that plugs into a Polyend Tracker and adds
(1) a Bluetooth PC keyboard turned into MIDI CC "typing", (2) an 8-encoder strip,
(3) a MIDI-in merge, (4) hardware MIDI thru to a DIN and a TRS port, and
(5) a passive stereo audio split. The Tracker runs custom firmware (TidalCycles port)
that the user is writing separately; this repo is only the ESP32 side.
The long-term goal is a custom PCB for the box, designed in KiCad (see pcb.md).

## Files
- CLAUDE.md          Context and working rules for Claude Code. Read first.
- README.md          This overview and the build phases.
- firmware-plan.md   ESP32 firmware architecture, key mapping, MIDI protocol.
- firmware/          The ESP32 firmware (ESP-IDF). Build, flash and test: firmware/README.md.
- hardware.md        Wiring tables for every section of the box.
- open-questions.md  Unverified assumptions to confirm before relying on them.
- pcb.md             Custom PCB plan (KiCad): scope, workflow, parts, layout rules.

## Build phases
Phase 0  Keyboard only. ESP32 pairs with the Redragon keyboard, prints key reports.
Phase 1  MIDI out only. Fixed CC on a timer to the Tracker (or a USB MIDI monitor).
Phase 2  Join: keyboard -> ASCII -> CC on the typing channel. START HERE.
Phase 3  Encoder strip (2x MCP23017 over I2C), relative CCs.
Phase 4  TRS MIDI in via H11L1, merged into the same output queue.
Phase 5  Hardware MIDI thru (H11L1 + 74HCT14) to DIN and TRS, with A/B switch.
Phase 6  Power, USB data isolation, shielded audio, enclosure (printed).
Phase 7  Custom PCB in KiCad replacing the prototype wiring (see pcb.md).

Phases 0 to 2 need only an ESP32 dev board, a TRS jack and three resistors.

## Parallel track: Tracker firmware adaptation
Run alongside Phases 0 to 2, before any CC numbers are fixed here.
- Adapt a Tracker firmware build to receive the typing CCs (channel 16, CC 20-22)
  and, later, the encoder CCs, so the CC mapping is pinned down early, from the
  receiving side.
- Test it first by sending CCs from a laptop (USB MIDI interface or the Tracker's
  USB MIDI) before the ESP32 exists, then with the Phase 2 ESP32.
- The agreed mapping is recorded in firmware-plan.md ("CC mapping") and is the single
  source of truth for both sides. Change it in both places together.

## Path to the PCB
Prototype on dev boards and modules first (Phases 0 to 5), then capture the proven
circuits as a KiCad schematic, then lay out the board. Each phase's wiring in
hardware.md becomes one schematic sheet. Do not start layout until the open
questions that affect circuits (2, 4, 5, 6, 8) are answered on hardware.
