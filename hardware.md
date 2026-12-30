# Hardware

Grounds: box GND connects to the Tracker through the USB plug and MIDI sleeves.
Audio ground is separate and only connects through the Tracker's 3.5 mm Out and Line In.
Never join audio ground to box GND inside the box.

## Phase 1-2 prototype (ESP32 only)
TRS jack to Tracker MIDI in, Type B (Polyend):
- GPIO17 -> 10 ohm -> ring
- 3.3 V -> 33 ohm -> tip
- GND -> sleeve
For a 5-pin DIN plug instead: ring = pin 5, tip = pin 4, sleeve = pin 2.
Power the ESP32 over its own USB.

## MIDI thru, hardware only (no ESP32)
Tracker MIDI out (TRS Type B) -> H11L1 -> 74HCT14 -> DIN and TRS.
- Tracker tip -> 220 ohm -> H11L1 pin 1. Ring -> pin 2. 1N4148 across 1-2, stripe to pin 1.
- H11L1: pin 6 = 5 V, pin 5 = GND, pin 4 (output) pulled to 5 V with 470 ohm.
- H11L1 pin 4 -> 74HCT14 pin 1. Pin 2 -> pin 3. Pin 4 = DIN stage.
  Pin 2 -> pin 5, pin 6 = TRS stage. Pins 14 = 5 V, 7 = GND. Unused inputs 9, 11, 13 to GND.
- DIN: 74HCT14 pin 4 -> 220 ohm -> DIN pin 5. 5 V -> 220 ohm -> DIN pin 4. DIN pin 2 = GND.
- TRS out: 74HCT14 pin 6 -> 220 ohm -> A/B switch. 5 V -> 220 ohm -> A/B switch.
  Sleeve = GND.
- Type B: tip = source (DIN 4), ring = data (DIN 5). Type A: tip = data, ring = source.
- A/B switch: DPDT swapping tip and ring.

## TRS MIDI in
A/B switch (DPDT ON-ON, swaps tip and ring) -> 220 ohm -> H11L1 pin 1, other pole -> pin 2,
1N4148 across pins 1-2, stripe to pin 1. Sleeve not connected. H11L1 pin 6 = 3.3 V, pin 5 = GND, pin 4 -> GPIO16 with 470 ohm to 3.3 V.

UNTESTED: this circuit has not been built yet. It can also be added to the standalone
keyboard receiver (Phase 2 prototype), for a MIDI clock and typing together; see "MIDI in
merge" in firmware-plan.md. Parts for that:
- 1x 3.5 mm TRS (stereo) jack for MIDI in
- 1x DPDT ON-ON switch, 6 terminals (A/B switch)
- 1x H11L1 optocoupler
- 1x 220 ohm and 1x 470 ohm resistor
- 1x 1N4148 diode

A/B switch wiring (each pole has a common in the middle and a terminal at each end):

| Terminal | Pole 1 | Pole 2 |
| :--- | :--- | :--- |
| Common (middle) | 220 ohm -> H11L1 pin 1 | H11L1 pin 2 |
| Type B end | jack tip | jack ring |
| Type A end | jack ring | jack tip |

So the jack's tip goes to pole 1 "B" and pole 2 "A", and its ring to pole 1 "A" and
pole 2 "B". The wrong position does no harm: the diode protects the H11L1 and no MIDI
arrives. Label the ends A and B.

With a 5-pin DIN jack instead, no switch is needed: pin 4 -> 220 ohm -> H11L1 pin 1,
pin 5 -> H11L1 pin 2, pin 2 not connected.

## Encoders
- I2C: GPIO21 SDA, GPIO22 SCL, 4.7k pull-ups to 3.3 V.
- MCP23017 #1 address 0x20 (A0-A2 GND). #2 address 0x21 (A0 to 3.3 V).
  VDD 3.3 V, VSS GND, RESET to 3.3 V. Mirror INTA/INTB. INT -> GPIO26 and GPIO27.
- Per chip, 4 encoders on GPA0-5 and GPB0-5 (A, B, switch each). Common pins to GND,
  internal pull-ups on. Do not use GPA7 or GPB7 as inputs (output only on current parts).

## Power
- USB-C power-only socket: VBUS -> 2 A fuse -> 5 V rail. CC1 and CC2 each 5.1k to GND.
- Add input filtering and over-voltage protection. No regulation needed if input is 5 V.
- ESP32 dev board regulates its own 3.3 V from 5 V. Check current budget (about 500 mA).
- Tracker USB-C plug: VBUS from the 5 V rail, GND, CC pin 22k to 5 V (advertises 1.5 A).
  No data lines on this path unless using the isolator below.

## USB data with isolation
- Separate laptop USB-C data socket: D+, D-, GND, VBUS to isolator side 1 only.
  CC1 and CC2 each 5.1k to laptop-side GND. Laptop VBUS never feeds the box.
- Use a high-speed (480 Mbps) isolator, e.g. ADuM4165 on a ready-made module first.
  The common ADuM3160 is 12 Mbps only.
- Side 2 D+/D- -> Tracker plug. Side 2 powered from box 5 V.

## Audio (passive, shielded)
Four full-size (1/4") mono jacks: Out L and R, In L and R. No active parts in either path.
- Out: 3.5 mm stereo plug in the Tracker's Out. Tip -> Out L tip, ring -> Out R tip,
  sleeve -> both Out sleeves.
- In: 3.5 mm stereo plug in the Tracker's Line In. In L tip -> plug tip, In R tip ->
  plug ring, both In sleeves -> plug sleeve. Line level only, no gain or pad.
- UNVERIFIED: is Line In stereo? Test it before wiring two In jacks (open-questions.md 16).
- One mono source: use In L and set "Line In Channel" to mono left in the Tracker's
  Config (stock firmware). The jacks are not linked to each other.
- The Tracker's Mic socket is not broken out.
- Keep the In sleeves and the Out sleeves apart inside the box; they meet in the Tracker.
  Use jacks with insulated bushings so a metal panel doesn't join them.
- Use shielded cable. Separate foil or copper-tape sub-enclosure with Kapton lining.
- Foil connects to audio ground at ONE point, at the Out plug. Keep foil off all other
  grounds. Keep it away from the ESP32 antenna, regulator and USB wiring.
- If hum remains: try a power bank, an isolated DC-DC stage, or isolation transformers
  with a bypass switch on the outputs.

## Enclosure
- Black, the full width of the Tracker.
- Small cutout, reached from the side, for the Tracker's power button. The Tracker's
  USB-C socket is right next to that button, so the plug and the cutout must share the space.
- No microSD notch: the card stays covered and files go over the USB data connection.
- Direct plug-in design: plugs on small daughterboards or short flex leads.
- Print a dummy to check port spacing and depth. Support the box so plugs carry no weight.
- ESP32 antenna at an edge, clear of metal.
