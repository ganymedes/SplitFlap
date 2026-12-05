# Ordering the PCB from JLCPCB

How to order the module PCB from JLCPCB, assembled except for the D1 Mini. You need one board per character. For a 10-character display, order 10, or 15 if you want spares.

The board is 2 layers, 40 × 80 mm. The smallest trace is 0.25 mm (10 mil), the vias are 0.3 mm, and all components are through-hole on the top side. Standard JLCPCB options cover everything.

## 1. Generate the production files in EasyEDA

The repo contains EasyEDA Standard source files, not Gerbers, so you generate the Gerbers first.

1. Open <https://easyeda.com/editor> (Standard edition) and log in. A JLCPCB account works.
2. **File → Open → EasyEDA Source…** and choose `PCB_PCB_SplitFlap_2023-06-04.json`. When asked, pick **Import File**. "Extract Libs" only copies the footprints into your library.
3. Press **Shift+B** to rebuild the copper fills.
4. **Design → Check DRC**. The **Design Manager → DRC Errors** list on the left should be empty.
5. Export three files:
   - **Fabrication → PCB Fabrication File (Gerber)** → *Generate Gerber*. This gives a `.zip`.
   - **Fabrication → BOM** → *Export BOM*. This gives a `.csv`.
   - **Fabrication → Pick and Place File** → *Export*. This gives a `.csv`, which JLCPCB calls the "CPL".

## 2. PCB options

Upload the Gerber `.zip` at jlcpcb.com → *Order now*. The dimensions and layer count are filled in from the file.

| Option | Choose | Why |
|---|---|---|
| Base Material | FR-4 | Standard |
| Layers | 2 | |
| Dimensions | 40 × 80 mm | Detected from the Gerbers |
| PCB Qty | 10 (or 15) | One per character |
| Product Type | Industrial/Consumer electronics | |
| Different Design | 1 | |
| Delivery Format | Single PCB | |
| PCB Thickness | 1.6 mm | |
| PCB Color | Green | Cheapest and fastest; other colours are fine |
| Silkscreen | White | Set automatically by the PCB colour |
| Material Type | FR4 TG135 | The branded laminates (KB6164, KB6165F TG155, Nan Ya) give no benefit here |
| Surface Finish | LeadFree HASL | Easy to solder and stores well. Avoid OSP (short shelf life) and ENIG (unnecessary cost) |

### High-spec options

| Option | Choose | Why |
|---|---|---|
| Outer Copper Weight | 1 oz | Enough for the currents |
| Via Covering | Tented | |
| Via Plating Method | Not Specified | |
| Min via hole size/diameter | 0.3 mm / (0.4/0.45 mm) | Matches the board's 0.3 mm vias. Smaller options only add cost |
| Board Outline Tolerance | ±0.2 mm (Regular) | |
| Confirm Production file | **Yes** | You approve JLCPCB's production files before manufacturing. Worth it for an imported design; adds about a day |
| Mark on PCB | Remove Mark | No order number printed on the board (formerly "Remove order number") |
| Electrical Test | Flying Probe Fully Test | Free |
| Gold Fingers, Castellated Holes, Edge Plating, Blind Slots, UL Marking, Humidity Indicator Card | No | Not needed |

## 3. PCB Assembly options

Turn on **PCB Assembly**.

| Option | Choose | Why |
|---|---|---|
| PCBA Type | **Standard** | Economic assembly handles surface-mount parts only; every part here is through-hole |
| Assembly Side | **Top Side** | All footprints are on the top |
| PCBA Qty | Same as PCB qty | |
| Tooling holes | Added by JLCPCB | |
| Confirm Parts Placement | **Yes** | You check part orientation in the preview (step 5) |
| Stencil Storage | No | |
| Fixture Storage | No | |
| Parts Selection | **By Customer (Self-Service)** | The BOM already contains the LCSC part numbers |

### Advanced options

| Option | Choose | Why |
|---|---|---|
| Bake Components | No | |
| Board Cleaning | No | |
| Packaging | Antistatic bubble film | Default |
| Depanel boards & edge rail before delivery | No | Boards are delivered as single PCBs |
| Flying Probe Test | No | The bare boards are already tested |
| Function test | No | |
| Photo Confirmation | No | Optional: photos of the finished boards for a small fee |
| Conformal Coating | No | |
| Special stencil | No | |
| Solder Paste | High temp. (default) | Irrelevant, because there are no paste-soldered parts |
| Nitrogen reflow soldering | No | |
| Assembly remark | No | |

Accept the assembly terms and click **Next**.

## 4. Upload the BOM and CPL, then match the parts

Upload the BOM and CPL `.csv` files. The parts should match automatically:

| Ref | Part | LCSC # |
|---|---|---|
| U4 | ULN2003APG (DIP-16) | C5251 |
| D1 | 1N4148 (DO-35) | C2992430 |
| 12VIN, 12VOUT | JST B2B-XH-AM (2-pin) | C161869 |
| HALL | JST B3B-XH-AM (3-pin) | C161870 |
| I2C-A, I2C-B | JST B4B-XH-AM (4-pin) | C161871 |
| CN2 (motor) | JST B5B-XH-AM (5-pin) | C161872 |
| U2 | 9-pin female header, 2.54 mm | C5224028 |
| **U1** | **Wemos D1 Mini** | **Not available, so untick it ("do not place")** |

If a part is out of stock, choose an equivalent through-hole part with the same footprint. These substitutes worked in November 2026, when the original parts were out of stock:

| Ref | Substitute | LCSC # | Note |
|---|---|---|---|
| 12VIN, 12VOUT | JST B2B-XH-A(LF)(SN) | C158012 | Same connector, without the locating peg |
| I2C-A, I2C-B | JST B4B-XH-A(LF)(SN) | C144395 | Same connector, without the locating peg |
| U4 | ULN2003A (DIP-16) | C93000 | Same chip from another manufacturer |

## 5. Check the placement preview

Before you confirm, check that:

- **U4 (ULN2003):** the notch and pin 1 match the outline printed on the board.
- **D1 (1N4148):** the stripe on the diode is on the same side as the stripe printed on the board (toward the HALL connector).
- **The JST connectors:** they are vertical, so what matters is that pin 1 of each part sits on pin 1 of its footprint. On HALL and I2C-A/B, pin 1 is GND. On 12VIN/12VOUT, check that the latch slot faces the same way as the outline printed on the board.

Rotate any part that's wrong, then confirm.

## 6. After ordering

1. **"Reviewed and approved" email.** JLCPCB checked your files and found no problems. They now prepare the production files. Nothing to do yet.
2. **Production file approval.** You chose "Confirm Production file: Yes", so you get a second email when the files are ready. Confirm within 48 hours to avoid delays. Open the order in *Order History*, check the outline, holes and silkscreen, and click **Confirm**. The order waits until you do. The bottom silkscreen shows a "That's what she said" image. It is part of the original design, not a JLCPCB error.
3. **Parts placement approval.** Check the placement image again (U4 pin 1, the D1 stripe, connector pin 1) and confirm it.
4. **Production and shipping.** Nothing else is needed from you. You get a tracking number when the order ships.

If JLCPCB finds a problem at any step, they email you and hold the order until you reply.

## 7. When the boards arrive

Follow the [soldering guide](../guides/soldering.pdf). In short:

- **Solder the D1 Mini (U1)** onto each board yourself. Use the ESP8266EX version without the metal shield (see the README).
- **Every board:** reroute the hall sensor from D3 to D0, add a 10 kΩ pullup on D0, and add a 10 nF capacitor between pins 8 and 9 of the ULN2003 (see the README's *Building Notes*).
- **Master board only:**
  - 2 × 4.7 kΩ pullups on SDA/SCL (D2/D1)
  - the reset button

## Parts JLCPCB doesn't assemble

Order these separately. The README's *Wiring* section shows where they connect.

- Wemos D1 Mini
- 28BYJ-48 **12 V** motor
- KY-003 hall sensor
- Neodymium disc magnet, 2 mm diameter × 1 mm thick, one per module. It sits in a 2.1 mm wide, 1 mm deep hole in the drum (FlapDrumInner / MiniRotor). David Königsmann's guide names this size but no grade. Before gluing it in, find the pole that switches the hall sensor's LED on and face that pole to the sensor.
- 12 V power supply (our estimate, not measured: 3 A or more for 10 modules with the motors on full drive, see the README's [Power](../README.md#power) section), 12 V → 5 V step-down converter (one per display; our pick: Waveshare DC5-36-TO-DC3V3-5, which comes set to 5 V), DC socket, and optionally a power switch. Without a switch, you turn the display on and off by plugging the supply in and out.
- JST-XH cable housings and crimp contacts

LCSC sells the cable housings: XHP-2, XHP-3, XHP-4, and SXH-001T-P0.6 contacts.

Ready-made double-ended JST-XH cables work too for the 12 V (2-pin) and I2C (4-pin) chain, but they must connect pin 1 to pin 1. Sellers usually call these "reverse side" (the latches of the two plugs face opposite ways). "Same side" cables swap the order: the same-side 2-pin cables we bought connect pin 1 to pin 2. To check a cable, hold both plugs the same way round (latch up, openings pointing the same way). The wire colours must be in the same order in both plugs.

To fix a same-side cable, re-pin one end:

1. On the side of the plug where you can see metal through two small windows, each window shows the contact's locking tab.
2. Press the tab in with a needle and pull the wire out gently.
3. Bend the tab out again a little, push the wire into its new slot until it clicks, and tug to check that it holds.
4. On a 2-pin cable, swap the two wires. On a 4-pin cable, reverse the order (1↔4, 2↔3).

The 3-pin hall cables don't need this: their sensor end goes onto the KY-003's bare pins and can be turned either way round. Plug it so that the wire from pin 1 (GND) of the HALL socket reaches **−** on the sensor. The wire colours don't matter, only that pin. Turned the wrong way round, **+** (the middle pin) still gets 5 V, but **−** and **S** swap. On our modules a sensor plugged that way still found the magnet. Our explanation, not measured: the sensor chip then reaches ground through a diode inside it, and the signal at D0 changes by much less than normal. So it works with little margin: check every sensor and turn the wrong ones round.
