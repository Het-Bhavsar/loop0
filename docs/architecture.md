# How it is put together

<p align="center"><img src="images/sketches/blocks.png" alt="Block diagram" width="100%"></p>

## Four boards

| Board | Size | Job |
|---|---|---|
| Main | 18.4 × 27.7 mm, 8 layers, 0.8 mm thick, parts on both sides | Processor, radio, memory, motion, power, the four lights |
| Sensor | 4 layers, rigid part with a flexible tail, one piece | Light, ECG, touch, skin temperature, wireless receiver, motor contacts |
| Charging coil | 2-layer flex, 3 turns | Picks up power through the top of the pod |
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
| TPS7A02 (U17) | A quiet 1.8 V for the radio's clock | |
| TPS63900 (U10), TPS22916 (U14) | 4.5 V for the pulse LEDs, with a switch the watchdog controls | |
| DRV2605L (U12), LP5562 (U13) | Motor, four lights | I2C |

**Why the slow start:** Ambiq warns that a 1.8 V supply rising in the wrong time window can erase the radio's own firmware (errata ERR125). U16 spreads the
rise to about 1.4 ms by calculation. Measure it before switching a board on and off many times.

## Sensor board

The ADPD4100 (U2) lights the LEDs, reads four photodiodes and measures the ECG and the touch of each contact. A black wall between the LEDs and
the photodiodes stops light that has not been through skin.

Each ECG contact reaches a spark clamp first and then two 249 kΩ resistors in a row, which hold a fault to 11 µA at 5.5 V. Touch goes through two capacitors in a row, so one may fail. **A qualified person
must approve this before anyone touches a powered band.**

## Antenna and finger pad

The frame is plastic. Inside its plain end sits a copper strip, the Bluetooth antenna, with two spring arms to the main board. In the long side is a steel pad: the third ECG contact and the
touch sensor for the finger. It must not rest on the wrist during an ECG; the band checks and refuses to record if it does.

## Charging

The pack slides on from the strap side. A switch feels the band and the transmitter (ST25R3916B) starts at 13.56 MHz, the way WHOOP charges. On the sensor board four diodes
and a 5 V regulator (NCP730) feed the charger on the main board. In simulation 36 % of the energy taken from the pack's cell reaches the band. There are no open metal charging pads
on the finished band. How well it works and what is still open: [charging.md](charging.md).
