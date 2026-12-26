# Start here

New to electronics? This page explains the whole project in plain words. You need no background for it.

## What it is

A band for your wrist, without a screen. It shines light into your skin and measures what comes back, day and night. From that it works out your
pulse. It also feels how you move, how warm your skin is, and it can record an ECG when you touch it with a finger of your other hand.
Everything it measures goes to your phone, and to nobody else.

It is made for research and learning. It is not a medical device. No complete band has been built yet: so far it lives on a computer.

## What is inside

<p align="center"><img src="images/sketches/exploded.png" alt="The band taken apart, layer by layer" width="70%"></p>

| Piece | What it does | Think of it as |
|---|---|---|
| **Sensor board** | Five small lights and four light sensors on the skin, and the ECG | the eyes |
| **Main board** | Processor, Bluetooth, memory, power | the brain |
| **Battery** | 120 mAh, about the size of a stamp | the fuel tank |
| **Charging coil** | Catches power through the plastic, without a plug | the fuel cap |
| **Motor and four lights** | Wakes you with a buzz, shows the battery | the voice |
| **Charger pack** | Slides onto the band and fills it, without a cable to the band | a power bank |

## How a heartbeat becomes a number

1. A green light flashes 25 times a second. Blood swallows green light.
2. With every beat a little more blood flows through your wrist, so a little less light comes back.
3. A sensor beside the light measures it. That gives a wave, one bump per heartbeat.
4. When your arm moves, the wave shakes. The motion sensor knows how the arm moved, and the firmware takes that part out.
5. The time between two bumps gives the heart rate. Small changes in that time give the heart-rate variability.
6. The band stores one line per minute. Your phone fetches them over Bluetooth and draws the pictures.

More: [signals.md](signals.md).

## Which file do I open?

| I want to | Open | With |
|---|---|---|
| look at the case | [`assembly.step`](../mechanical/assembly/assembly.step) | [FreeCAD](https://www.freecad.org), Fusion, or any 3D viewer for STEP |
| see the sizes on paper | [Pod](../mechanical/drawings/Loop0_E8_Pod_Drawings.pdf), [charger pack](../mechanical/drawings/Loop0_E8_Charger_Pack_Drawings.pdf) | any PDF reader |
| print a part of the case | the `stl` folders in [`mechanical/`](../mechanical) | the slicer of your 3D printer |
| read a circuit | the schematic PDFs, linked on the [front page](../README.md#schematics) | any PDF reader |
| change a circuit | [`Loop0.epro2`](../hardware/easyeda/Loop0.epro2) | [EasyEDA Pro](https://pro.easyeda.com), free |
| buy the parts | [parts list](../hardware/parts-list.md) | any browser |
| flash a chip | [`ready-to-flash`](../firmware/ready-to-flash) | the tool named there for each chip |
| try the app without a band | [`app/phone`](../app/phone/README.md) | Flutter. Tap "No band yet? Look around with a made-up one" |
| play with the data in Python | [`sdk/python`](../sdk/README.md) | Python 3 |
| run the band's software on my computer | [build-and-test.md](build-and-test.md) | a C compiler |

## Words you will meet

| Word | Meaning |
|---|---|
| **PCB** | The board that holds and connects the parts |
| **Schematic** | The circuit as a drawing: what is connected to what |
| **Gerber** | The files a factory needs to make a board, one per layer |
| **BOM** | The list of parts, "bill of materials" |
| **Layer** | A board is a sandwich. Ours has up to eight sheets of copper |
| **Rigid-flex** | A board with a hard part and a bendable part in one piece |
| **STEP, STL** | 3D files. STEP to measure and change, STL to print |
| **Firmware** | The software inside the band |
| **PPG** | Pulse measured with light |
| **ECG** | The heart's electric signal, measured with two hands |
| **HRV** | Heart-rate variability: how much the time between beats changes |
| **SDK** | Ready-made code to talk to the band from your own program |
| **GreenPAK** | A tiny chip that watches the processor. If the software hangs, it turns the lights off and restarts it |

## Three rules

1. **Do not wear or touch a powered band** until a qualified person has approved the skin electrode circuit.
2. **Do not order boards yet.** [open-items.md](open-items.md) says what must be settled first.
3. **Never use a swollen or damaged battery.**

## I want to help

You don't need to be an engineer. Reading a page and telling me what you did not understand helps. Open an issue, or see [CONTRIBUTING.md](../CONTRIBUTING.md).
