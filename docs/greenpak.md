# GreenPAK (U5, SLG46826V)
A second pair of hands: if the Ambiq firmware hangs, the GreenPAK switches the pulse LEDs off, then resets the processor. It never sees the ECG.

**On the schematic:** main board, sheet 6 of 7, U5. The other three boards do not have one.

**Status.** The chip file is written: [`loop0_greenpak.hex`](../firmware/greenpak/loop0_greenpak.hex). A small simulator of the chip that reads only that file, not published here, passes every fault case at the slowest, nominal and fastest clock. The programmer code passes against a simulated chip and builds for an ESP32. **Nothing was tried on a real chip yet.** The file was made from the register map in the datasheet, not in Renesas Go Configure, and that program has not opened it. Page numbers below are from datasheet revision 3.16, those in the code from revision 3.25.

| File | |
|---|---|
| `firmware/greenpak/loop0_greenpak.hex` | The chip file, 256 bytes. Intel HEX |
| `firmware/greenpak/loop0_greenpak.txt` | Every setting in it: bits, value, meaning |
| `firmware/greenpak/loop0_greenpak_programmer/` | Arduino sketch that writes the chip, reads it back and tests all functions |

## What to buy
Prices and stock seen on 26 Dec 2026. Buy it yourself; nothing was ordered.

| For | Part | Notes |
|---|---|---|
| **Trying it on the bench** | Renesas **SLG46826V-DIP**, about CAD 8, 140 at [Mouser](https://www.mouser.ca/en/ProductDetail/Renesas-Dialog/SLG46826V-DIP) | The chip already soldered on a breadboard-size board. Its 20 pins have the chip's own numbers and the capacitor at VDD is fitted ([guide](https://www.renesas.com/en/document/qsg/slg46826v-dip-proto-board-quick-start-guide)), so the table below fits as it is |
| | An ordinary ESP32 board (ESP32-WROOM-32, 3.3 V) with a data cable | Not S2, S3 or C3 |
| | Two 4.7k resistors, breadboard, 13 wires | The board's own pull-ups are optional and may be missing |
| **Chips for the band** | Bare **SLG46826V**, STQFN-20, 2 × 3 mm: C5334557 at LCSC/JLCPCB, about USD 2.65, only **14 in stock**. Mouser: none | Not SLG46826**G**, that is another package |
| | Renesas **SLG46826V-SKT**, about CAD 112, 9 at [Mouser](https://www.mouser.ca/en/ProductDetail/Renesas-Dialog/SLG46826V-SKT) | Socket adapter with 20 bare chips. It is made for Renesas' own programming board: check that its pins can be reached before you buy it for the ESP32 |

## Program a chip
Wire the chip to a 3.3 V ESP32 board. Never a 5 V board.

| GreenPAK pin | ESP32 |
|---|---|
| 1 (VDD) and 14 (VDD2) | 3V3, with 100 nF to ground right at the chip |
| 11 (GND) | GND |
| 8 (SCL) | GPIO22, and 4.7k to 3V3 |
| 9 (SDA) | GPIO21, and 4.7k to 3V3 |
| 13 (kick) | GPIO25 |
| 16 (charger) | GPIO26 |
| 17 (LEDs allowed) | GPIO27 |
| 2 (LED supply on) | GPIO32 |
| 12 (tripped) | GPIO33 |
| 18 (reset) | GPIO14 |

Load the finished [`greenpak_programmer_esp32.bin`](../firmware/ready-to-flash/README.md#greenpak), or open `firmware/greenpak/loop0_greenpak_programmer` in Arduino and upload it. Then open the serial monitor at 115200. Press `p` to write, then `t` to test. For another 3.3 V board change the six pin numbers in the sketch.

What it does: it erases and writes only the pages that differ, reads them back, restarts the chip and checks that it runs on the new settings. It never touches the lock page or the maker's page, and refuses a file that would lock the chip.
Then it kicks the watchdog, stops, and times the light and reset lines, about a minute. Every line must say ok. **A chip with one failed line does not go on a board.**

If the power fails halfway, do it again. **Program it before assembly.** A blank chip may not see 1.8 V signals on its I2C pins.

## Two lines that swapped jobs
Pin 12 (IO7) can only be an **output** (p.8, 11). The first design used it as the input for "LEDs allowed", so the pulse LEDs could never have come on. The two lines swapped jobs in the firmware and here, but **the net names in the schematic are still the old ones. Read this table, not the names:**

| Pin | Net name on the board | What it does now | Setting |
|---|---|---|---|
| 2 (IO0) | LED_SAFE | LED supply on | Output, push-pull 1x. Battery side. R5 keeps it low while the chip is blank |
| **12 (IO7)** | **LED_EN** | **"The watchdog has tripped", to the Ambiq (GPIO83)** | Output, open drain NMOS 1x. Low = tripped. The Ambiq pulls it up |
| 13 (IO8) | WDT_KICK | Sign of life from the Ambiq (GPIO84), changes every 40 ms | Low-voltage digital input, no pull |
| 16 (IO10) | CHG_PG | Charger present = low. R3 pulls it up | Low-voltage digital input, no pull |
| **17 (IO11)** | **GPAK_IRQ** | **"LEDs allowed", from the Ambiq (GPIO38)** | Low-voltage digital input, **100k pull-down** (p.19): dark while the Ambiq is in reset |
| 18 (IO12) | MCU_RST | Processor reset | Output, open drain NMOS 1x. Never push-pull |
| 8, 9 | SCL, SDA | Programming | Low-voltage inputs. Otherwise a high needs 0.7 x battery voltage (p.19), more than the 1.8 V bus gives |
| 3-7, 10, 15, 19, 20 | not connected | | Inputs with 1M pull-down. Pin 10: output, low |

Low-voltage inputs switch between 0.5 V and 1.25 V (p.14), so 1.8 V signals are safe on them.

## What is in the file
These are also the settings to enter by hand in Go Configure, if you want to compare.
| Block | Setting |
|---|---|
| Oscillator 0 | 2.048 kHz, **force power-on**, pre-divider 1. Costs 0.65 to 0.83 uA (p.22). Oscillators 1 and 2 off |
| CNT/DLY1, 8 bit | Frequency detect, **both edges**, clock OSC0/64, data 31, output not inverted. Input: pin 13. High while kicks arrive less than 1.0 s apart (p.78) |
| CNT/DLY2, 8 bit | The same with clock OSC0/512 and data 31: 8.0 s |
| CNT/DLY3, 8 bit | One-shot, **falling edge**, clock OSC0/1, data 40: 20 ms (p.77). Output not inverted. Input: CNT/DLY2 output. The Ambiq needs at least 0.1 ms (its datasheet p.213) |
| 3-bit LUT0 | AND of pin 17, pin 16 and CNT/DLY1 output. Truth table: only 1-1-1 gives 1. Output: pin 2 |
| 3-bit LUT1 | The opposite of CNT/DLY3 output: high, and low for 20 ms at a reset |
| Pin 12 | From CNT/DLY1 output |
| Pin 18 | From LUT1 |
| Power-up values | All three timers low |

**Changed from the first plan:** timer 3 used its own "inverted output" option. The datasheet does not say whether the power-up value applies before or after that option. The wrong guess would hold the processor in reset for good, so LUT1 does the inverting instead.

With the clock at its limits (1.900 to 2.093 kHz, p.26) the lights go out 0.98 to 1.12 s after the last kick, and the reset comes 7.8 to 8.9 s after it. The Ambiq's own watchdog acts at 4 s, so it is first.

## What it cannot do
- If the Ambiq hangs again before its first two kicks, the GreenPAK does not reset it a second time. That is on purpose, or it would interrupt programming. The LEDs stay off and the Ambiq's own watchdog is still there.
- After a watchdog reset the band must kick again within about 3.8 s, or it gets one more reset. Measure the start-up time.
- It cannot see a fault inside the LED driver, only cut its supply.

## Test on the first chips, then on the first board
The sketch's `t` covers the first six rows at 3.3 V. The rest needs a bench supply, a level shifter for the 1.8 V side and a meter.
| Do | Must happen |
|---|---|
| Kick every 40 ms, LEDs allowed, no charger | Pin 2 high, pin 18 never low |
| Stop the kick, high and then low | Pin 2 low within 1.2 s. One 20 ms low on pin 18 after 7.8 to 8.9 s |
| No kick at all after power-up, 60 s | Pin 2 low, pin 18 never low |
| Kick every 3 s | Pin 2 low, no reset |
| Charger pin low while the light is on | Pin 2 low at once |
| Pin 17 open | Pin 2 low |
| Supply 3.0, 3.7 and 4.2 V with VDD2 at 1.8 V | The same results. Pin 2 follows the battery, pins 12 and 18 never above 1.8 V |
| VDD first, then VDD2, and the other way round | No pulse on pin 2 or 18 |
| Current at 4.2 V, everything idle | About 1 to 2 uA |
| Read back over I2C at 1.8 V | Works. It answers on 0x08 to 0x0F by default (p.119): nothing else on this bus may use those |

