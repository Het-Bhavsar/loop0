<p align="center">
  <img src="docs/images/renders/case-hero.jpg" alt="LOOPØ, a dark knit band with four small lights at its end and a steel pad in its side" width="100%">
  <br><sub>Render</sub>
</p>

<h1 align="center">LOOPØ</h1>

<p align="center">
  <b>An open wrist band with no screen, for people who want their raw data.</b><br>
  Pulse light, ECG, motion and skin temperature. Boards, case, firmware, phone app and data format, all here.
</p>

<p align="center">
  <a href="docs/start-here.md">Start here</a> ·
  <a href="#why">Why</a> ·
  <a href="#inside">Inside</a> ·
  <a href="#next-to-a-whoop-50">Next to a WHOOP 5.0</a> ·
  <a href="#the-app">App</a> ·
  <a href="#schematics">Schematics</a> ·
  <a href="#whats-in-this-repository">Repository</a> ·
  <a href="#where-it-stands">Where it stands</a> ·
  <a href="CHANGELOG.md">What changed</a> ·
  <a href="CONTRIBUTING.md">Contribute</a> ·
  <a href="#licence">Licence</a>
</p>

**New to electronics?** [Start here](docs/start-here.md): the whole project in plain words.

For research, not a medical device. Read the [open items](docs/open-items.md) before you build or wear one.

---

## Why

Bands like this collect the most useful health signal there is: your body, all day and all night, for months. But the
raw signal stays with the company. You get scores.

LOOPØ keeps the raw light, motion and ECG on the band, about 23 days of it by calculation, and hands it to you over Bluetooth in a
documented format. No account, no cloud, no membership.

## Inside

<p align="center">
  <img src="docs/images/sketches/exploded.png" alt="Exploded sketch of the band: skin plate, window, light wall, sensor board, motor, battery, main board, shell, charging coil, antenna strip, frame and band plate" width="80%">
</p>

| | |
|---|---|
| **Pod** | 37.6 × 24.8 × 10.4 mm, 43.3 × 25 mm with the frame |
| **Processor and radio** | Ambiq Apollo4 Blue Plus, Bluetooth LE. A small antenna strip sits inside the plastic frame |
| **Light** | Three green, one red and one infrared LED, four photodiodes, Analog Devices ADPD4100 |
| **ECG** | Two steel electrodes on the skin, a steel pad in the side for a finger of the other hand. [Manual](docs/ecg-manual.md) |
| **Motion** | TDK ICM-45686, 100 readings a second, also used to clean the pulse signal |
| **Skin temperature** | ams AS6221 |
| **Memory** | 8 MB NOR for the minute log, 512 MB NAND for raw signals |
| **Guard** | Renesas GreenPAK: if the firmware hangs, it switches the LEDs off and resets the processor |
| **Charging** | Wireless at 13.56 MHz, from a pack with its own battery that slides onto the band. [How](docs/charging.md) |
| **Battery** | [LiPol LP402020](https://www.lipobatteries.net/product/3-7v-hot-selling-standard-lipo-batteries-lp402020-120mah-0-444wh/), 120 mAh, 4.0 × 20 × 21 mm, with protection board. 12 days by calculation, 8 at worst |
| **Boards** | Main 18.4 × 27.7 mm, 8 layers, 0.8 mm thick. Sensor board 4 layers, rigid-flex. Coil on a 2-layer flex. Charger 34 × 43 mm, 4 layers |

<p align="center">
  <img src="docs/images/sketches/blocks.png" alt="Block diagram of the sensor board, main board and charger pack" width="100%">
</p>

<p align="center">
  <img src="docs/images/sketches/skin-side.png" alt="Sketch of the side that touches the skin, with the electrodes and the light window" width="100%">
</p>

<p align="center">
  <img src="docs/images/sketches/charging.png" alt="Sketch of the charger pack sliding onto the band" width="100%">
</p>

## Next to a WHOOP 5.0

I used the WHOOP 5.0 as the yardstick: same kind of processor, same light layout, and the large parts in the same places on
a board of the same shape. The circuit, tracks, antenna, case lock and firmware are my own.

<p align="center">
  <img src="docs/images/pcb-side-by-side.jpg" alt="WHOOP 5.0 main board, drawn from measurements, beside renders of the LOOPØ main board, front and back, at one scale" width="100%">
</p>

The WHOOP side is a drawing I measured from the photos in its public FCC filing. The photos belong to WHOOP, so they are not
copied here. Open them and hold them against the renders:

| Real WHOOP photos | Where |
|---|---|
| WHOOP 5.0 taken apart: main board front and back, sensor board, battery | [FCC filing 2AJ2X-WG50, internal photos](https://fccid.io/2AJ2X-WG50/Internal-Photos/STC-2-WG50-Internal-Photos-8261117) |
| Its slide-on charger taken apart | [FCC filing 2AJ2X-WB50, internal photos](https://fccid.io/2AJ2X-WB50/Internal-Photos/STC-2-WB50-Internal-Photos-8260950) |
| Teardown with the chips named | [TechInsights, on Electronics360](https://electronics360.globalspec.com/article/23159/techinsights-teardown-whoop-5-0) |

<p align="center">
  <img src="docs/images/renders/case-skin.jpg" alt="Skin side: five LEDs in a row, four photodiodes, two steel electrodes" width="49%">
  <img src="docs/images/renders/case-with-charger.jpg" alt="The charger pack on the band" width="49%">
</p>
<p align="center">
  <img src="docs/images/renders/sensor-board-back.jpg" alt="Sensor board, skin side, with LEDs and photodiodes" width="49%">
  <img src="docs/images/renders/charger-board-front.jpg" alt="Charger board with the coil in its copper" width="49%">
</p>

| | WHOOP 5.0 | LOOPØ |
|---|---|---|
| Size of the pod | 34.7 × 24 × 10.6 mm | 37.6 × 24.8 × 10.4 mm, larger with its frame |
| Light | 5 LEDs, 4 photodiodes | the same layout, ordinary 0603 LEDs |
| Light readings | 26 a second | 25 a second |
| ECG | only on the MG | yes, not proven yet |
| Battery life | 14 days | about 12 by calculation, not measured |
| Water | 10 m for 2 hours | not proven |
| Raw signals for you | no | yes |
| Membership | needed | none |

Every feature, part by part, with sources: [docs/whoop-5.0.md](docs/whoop-5.0.md).

## The app

**iPhone**

<p align="center">
  <img src="app/screens/iphone/1-today.png" alt="iPhone: recovery, strain, heart rate and sleep" width="19%">
  <img src="app/screens/iphone/2-sleep.png" alt="iPhone: a night with estimated stages" width="19%">
  <img src="app/screens/iphone/3-body.png" alt="iPhone: live pulse" width="19%">
  <img src="app/screens/iphone/4-ecg.png" alt="iPhone: recording an ECG" width="19%">
  <img src="app/screens/iphone/5-band.png" alt="iPhone: battery and settings" width="19%">
</p>

**Android**

<p align="center">
  <img src="app/screens/android/1-today.png" alt="Android: recovery, strain, heart rate and sleep" width="19%">
  <img src="app/screens/android/2-sleep.png" alt="Android: a night with estimated stages" width="19%">
  <img src="app/screens/android/3-body.png" alt="Android: live pulse" width="19%">
  <img src="app/screens/android/4-ecg.png" alt="Android: recording an ECG" width="19%">
  <img src="app/screens/android/5-band.png" alt="Android: battery and settings" width="19%">
</p>

Today, sleep, live pulse, ECG and the band. One code base, no account, and nothing leaves the phone unless you share it. Taken on a simulated iPhone 17 and an
Android 14 emulator, with made-up data. [More screens](app/README.md)

## Schematics

<p align="center">
  <img src="docs/images/schematics/main-1.png" alt="Main board: charging and cell" width="49%">
  <img src="docs/images/schematics/main-3.png" alt="Main board: processor" width="49%">
</p>
<p align="center">
  <img src="docs/images/schematics/main-6.png" alt="Main board: GreenPAK supervisor (U5), motor and lights" width="49%">
  <img src="docs/images/schematics/main-5.png" alt="Main board: memory and motion" width="49%">
</p>
<p align="center">
  <img src="docs/images/schematics/sensor-3.png" alt="Sensor board: skin electrodes" width="49%">
  <img src="docs/images/schematics/charger-2.png" alt="Charger pack: wireless transmitter" width="49%">
</p>

One block per function, signals from left to right, and a note where a value needs a reason. Fifteen sheets in all. The GreenPAK is U5, on sheet 6 of the main board.

| Board | Schematic | Board files | Fabrication |
|---|---|---|---|
| Main | [PDF](hardware/main-board/schematic/Loop0_Main_Board_Schematic.pdf) | [PCB PDF, STEP](hardware/main-board/pcb) | [Gerbers, BOM, positions](hardware/main-board/production) |
| Sensor | [PDF](hardware/sensor-board/schematic/Loop0_Sensor_Board_Schematic.pdf) | [PCB PDF, STEP](hardware/sensor-board/pcb) | [Gerbers, BOM, positions](hardware/sensor-board/production) |
| Charging coil | [PDF](hardware/charging-coil/schematic/Loop0_Charging_Coil_Schematic.pdf) | [PCB PDF, STEP](hardware/charging-coil/pcb) | [Gerbers](hardware/charging-coil/production) |
| Charger pack | [PDF](hardware/charger-board/schematic/Loop0_Charger_Board_Schematic.pdf) | [PCB PDF, STEP](hardware/charger-board/pcb) | [Gerbers, BOM, positions](hardware/charger-board/production) |

**Parts:** [every part with maker, part number and order code](hardware/parts-list.md). **Firmware:** [finished files to flash](firmware/ready-to-flash).

All four boards are in **one EasyEDA Pro project**, [`Loop0.epro2`](hardware/easyeda/Loop0.epro2), each with its own schematic and layout. Import it in EasyEDA Pro (File → Import).

### Case

<p align="center">
  <img src="docs/images/drawings/pod.png" alt="Drawing of the pod with its sizes: 43.29 by 25 by 12.5 millimetres" width="49%">
  <img src="docs/images/drawings/charger-pack.png" alt="Drawing of the charger pack with its sizes: 46.6 by 37.6 by 19.61 millimetres" width="49%">
</p>

| | Drawings | 3D files |
|---|---|---|
| Pod | [PDF, 16 sheets](mechanical/drawings/Loop0_E8_Pod_Drawings.pdf) | [STEP](mechanical/pod/step), [STL](mechanical/pod/stl) |
| Charger pack | [PDF, 7 sheets](mechanical/drawings/Loop0_E8_Charger_Pack_Drawings.pdf) | [STEP](mechanical/charger-pack/step), [STL](mechanical/charger-pack/stl) |
| Everything together | first sheet of each | [STEP](mechanical/assembly) |

## What's in this repository

```
hardware/
  easyeda/          one EasyEDA Pro project with all four boards, editable
  main-board/  sensor-board/  charging-coil/  charger-board/
      schematic/    PDF, Altium SchDoc
      pcb/          PDF, STEP, renders, Altium PcbDoc
      production/   Gerbers, BOM, positions, IPC-D-356 netlist
mechanical/
  drawings/                          PDF drawings with sizes
  pod/  charger-pack/  assembly/     STEP and STL of every part
  parts-list.md     every part with maker, part number and order code
firmware/           band (Zephyr, Apollo4) and charger (CH32V003), with tests that run on a PC
  ready-to-flash/   finished files for every chip, with the commands
protocol/           the Bluetooth protocol, one definition
sdk/                Python, JavaScript and Dart: connect, download, scores with open formulas
app/                the phone app, Flutter, for iPhone and Android
docs/               how it works, open items, comparison, build and test
```

## Where it stands

| | |
|---|---|
| Schematics | Complete. Every connection compared with the board |
| Boards | Routed by hand. EasyEDA's rule check: 0 errors on all four. Inside the limits JLCPCB and PCBWay publish. No maker has confirmed them yet |
| Parts | Maker and part number for every part, and an [order code](hardware/parts-list.md) for all but the motor and the charger's battery, checked for value, size, voltage and stock. A few chips are [scarce](docs/open-items.md#before-ordering-boards) |
| Case | Fits in the CAD model with the real part sizes. [Drawings](mechanical/drawings) with sizes, tolerances not agreed yet |
| Antenna | Simulated: about a quarter of the power leaves the worn band, 15 % if it is soaked with sweat. To be tuned on a real one |
| Firmware | Band and charger pack: tests pass on a PC against models of the chips, and both compile for their chips. Never run on one |
| Phone app | Runs on a simulated iPhone, with the firmware on a computer, and on an Android emulator. Never tried with a band |
| GreenPAK | Chip file and programmer written, tested in simulation. Not on a real chip |
| Charging | Drawn, checked and simulated. The skin gets warm: about 41 °C in a normal room. Coils to be tuned on real ones |
| Pulse, HRV, sleep code | Tested with made-up signals. Sleep stages with recordings from another watch: 63 of 100 minutes right |
| Update over Bluetooth | Written. Signed, and the old firmware comes back if the new one fails. Tested on a computer, not yet over a radio |
| Whole band on a computer | All firmware files together, from pairing to an update: 13 stories and 5 from the app pass |
| Static and radio noise | Calculated. The band is quiet, and the skin electrodes take a 15 kV spark. Open: a spark onto the USB contact of the charger, and mains hum in the ECG |
| First band | Not built |

How all of it was tested: [docs/testing.md](docs/testing.md).

### Bench tests

| Part | Setup | Result |
|---|---|---|
| Pulse light, ADPD4100 | Analog Devices evaluation board, green LED, on my wrist | Clean pulse, within 2 bpm of my WHOOP |

One person, one comparison, and the evaluation board's own optics, not the LOOPØ sensor board.

What must happen before anyone orders boards: [docs/open-items.md](docs/open-items.md).

## Help wanted

If you know rigid-flex, wearable ECG safety, small antennas, or have a chest strap and patience, open an issue.
[CONTRIBUTING.md](CONTRIBUTING.md) says how.

## Licence

Copyright 2026 Het Bhavsar.

| Folder | Licence |
|---|---|
| `hardware/`, `mechanical/` | [CERN Open Hardware Licence v2, Strongly Reciprocal](LICENSE) |
| `firmware/`, `sdk/`, `protocol/`, `app/` | [Apache License 2.0](firmware/LICENSE) |
| `docs/`, this page and the pictures | [Creative Commons Attribution-ShareAlike 4.0](docs/LICENSE) |

You may build, change and sell it. If you do, publish your changes to the hardware under the same licence and keep the notices. The name
LOOPØ is not part of the licence. Other people's work in here: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

LOOPØ is not made by, linked to or approved by WHOOP. WHOOP is a trademark of WHOOP, Inc.

---

**P.S.** I have been a WHOOP user for a year and a half, and I love it. I just wish the ecosystem were more open. Data like
this is critical for building foundational health models, so open hardware with sensors of this grade can really help
all of us.

— Het
