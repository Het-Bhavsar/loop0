# How it is put together

<p align="center"><img src="images/sketches/blocks.png" alt="Block diagram" width="100%"></p>

## Four boards

| Board | Size | Job |
|---|---|---|
| Main | 18.4 × 27.7 mm, 8 layers, 0.5 mm thick, parts on both sides | Processor, radio, memory, motion, power, the four lights |
| Sensor | 4 layers, rigid part with a flexible tail, one piece | Light, ECG, touch, skin temperature, wireless receiver, motor contacts |
| Charging coil | 2-layer flex, 2 × 12 turns | Picks up power through the top of the pod |
| Charger pack | 34 × 43 mm, 4 layers | USB-C, its own cell, 5 V supply, transmitter with the coil in the copper |

The main board has a U-shaped cut so the round motor can sit beside the battery. The tail of the sensor board folds up and plugs into the main
board, so there is no loose cable.

## Main board

| Part | What it does | Talks over |
|---|---|---|
| Apollo4 Blue Plus (U1) | Runs everything, Bluetooth LE | |
| ICM-45686 (U3) | Motion, 100 readings a second | SPI |
| W25Q64JW (U6) | One record a minute, more than 200 days | SPI |
| MT29F4G01 (U7) | Raw light, motion and ECG | SPI |
| SLG46826 (U5) | Watchdog outside the processor: LEDs off, then reset | 4 lines |
| BQ21061 (U8), AP6683 (U15), MAX17048 (U11) | Charging, cell protection, cell level | I2C |
| TPS62743 (U9), TPS22916 (U16) | 1.8 V, and a slow start for the radio supply | |
| TPS63900 (U10), TPS22916 (U14) | 4.5 V for the pulse LEDs, with a switch the watchdog controls | |
| DRV2605L (U12), LP5562 (U13) | Motor, four lights | I2C |

**Why the slow start:** Ambiq warns that a 1.8 V supply rising in the wrong time window can erase the radio's own firmware (errata ERR125). U16 spreads the
rise to about 1.4 ms by calculation. Measure it before switching a board on and off many times.

## Sensor board

The ADPD4100 (U2) lights the LEDs, reads four photodiodes and measures the ECG and the touch of each contact. A black wall between the LEDs and
the photodiodes stops light that has not been through skin.

Each ECG contact goes through 499 kΩ, which holds a fault to 11 µA at 5.5 V. Touch goes through two capacitors in a row, so one may fail. **A qualified person
must approve this before anyone touches a powered band.**

## The frame does three jobs

The steel frame is the Bluetooth antenna, the third ECG contact and the touch sensor for the finger. Two pins join it to the main board. It must not rest on
the wrist during an ECG; the band checks and refuses to record if it does.

## Charging

The pack slides on from the strap side. A switch feels the band, the transmitter (IP6829) starts, and the receiver (BQ51003) on the sensor board makes 5 V for the
charger on the main board. The calculated yield from coil to coil is 58 to 64 %. There are no open metal charging pads on the finished band.
