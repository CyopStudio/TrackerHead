# Custom PCB (KiCad)

Goal: one custom PCB that replaces the prototype wiring in hardware.md, sized for the
direct plug-in enclosure. Status: planning only. Nothing drawn yet.

## Tools
- KiCad (latest stable 9.x or newer; record the exact version used here).
- Project lives in pcb/ in this repo: pcb/TrackerHead.kicad_pro, .kicad_sch, .kicad_pcb.
- Project-local symbol and footprint libraries in pcb/lib/, so the repo builds anywhere.
- Commit the KiCad files; ignore backups (*-backups/, *.kicad_prl, fp-info-cache).

## Workflow
1. Prove each circuit on the prototype first (Phases 0 to 5 in build-phases.md).
2. Schematic, one hierarchical sheet per section of hardware.md:
   power, ESP32, MIDI out, MIDI in, MIDI thru, encoders (I2C), USB isolation, audio.
3. Run ERC until clean. Review the schematic with the user before layout.
4. Board outline and connector placement from measurements of the real Tracker and a
   printed dummy (see Enclosure in hardware.md).
5. Layout, then DRC against the chosen fab's rules.
6. Generate Gerbers, drill files, BOM and placement files. Order a small first batch.
7. Bring-up checklist per sheet, mirroring the build phases.

## Design rules carried over from hardware.md
- Audio ground stays separate from box GND. Passive audio path and its shield connect
  to audio ground at one point only, at the Out plug.
- Four 1/4" jacks: audio Out L/R and In L/R. Keep the In and Out sleeves on separate nets.
- ESP32 antenna at a board edge, with the module's keep-out (no copper, no ground
  pour, no parts) under and around it. Keep it away from audio and USB.
- MIDI opto inputs (H11L1) keep isolation: no copper links between the MIDI input
  side and box GND except as drawn.
- USB isolator: keep its two sides apart with a clear isolation gap on all layers.
- USB-C: CC resistors as in hardware.md; D+/D- as a 90 ohm differential pair if the
  data path is on this board.
- 5 V input fuse, filtering and over-voltage protection close to the input socket.

## To decide (see open-questions.md 10 to 12)
- ESP32 module vs. dev board on headers.
- Connector parts that line up with the Tracker's ports.
- Layer count (2-layer likely enough; 4-layer if the USB isolator or audio needs it).
- Fab and assembly method.
