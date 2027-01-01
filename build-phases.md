# Build phases

These are the phases of the ESP32 box. The separate Raspberry Pi prototype has its own build
order in [pi-box.md](pi-box.md) (plan, 2027-01-01).

Phase 0  Keyboard only. ESP32 pairs with the Redragon keyboard, prints key reports.
Phase 1  MIDI out only. Fixed CC on a timer to the Tracker (or a USB MIDI monitor).
Phase 2  Join: keyboard -> ASCII -> CC on the typing channel. START HERE.
Phase 3  TRS MIDI in via H11L1, with A/B switch, merged into the same output queue.
Phase 4  Encoder strip (2x MCP23017 over I2C), relative CCs.
Phase 5  Hardware MIDI thru (H11L1 + 74HCT14) to DIN and TRS, with A/B switch.
Phase 6  Power, USB data isolation, shielded audio, enclosure (printed).
Phase 7  Custom PCB in KiCad replacing the prototype wiring (see pcb.md).

Phases 3 and 4 were swapped on 2026-12-30: MIDI in now comes before the encoders.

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
