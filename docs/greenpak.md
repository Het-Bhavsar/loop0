# GreenPAK (U5, SLG46826V): build sheet
A second pair of hands: if the Ambiq firmware hangs, the GreenPAK switches the pulse LEDs off, then resets the processor. It never sees the ECG.

**Status.** The plan was checked on paper: pins, timing at the slowest and fastest clock, fault cases. **The chip file does not exist and nothing was tried on a chip.** It has to be entered in Renesas Go Configure and tested on their development kit. Pages are from the Renesas datasheet, revision 3.16.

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

## What to enter in Go Configure
| Block | Setting |
|---|---|
| Oscillator 0 | 2.048 kHz, **force power-on**, pre-divider 1. Costs 0.65 to 0.83 uA (p.22). Oscillators 1 and 2 off |
| CNT/DLY1, 8 bit | Frequency detect, **both edges**, clock OSC0/64, data 31, output not inverted. Input: pin 13. High while kicks arrive less than 1.0 s apart (p.78) |
| CNT/DLY2, 8 bit | The same with clock OSC0/512 and data 31: 8.0 s |
| CNT/DLY3, 8 bit | One-shot, **falling edge**, clock OSC0/1, data 40: 20 ms (p.77). Output **inverted**. Input: CNT/DLY2 output. The Ambiq needs at least 0.1 ms (its datasheet p.213) |
| 3-bit LUT | AND of pin 17, pin 16 and CNT/DLY1 output. Truth table: only 1-1-1 gives 1. Output: pin 2 |
| Pin 12 | From CNT/DLY1 output |
| Pin 18 | From CNT/DLY3 output |
| Power-up values | CNT/DLY1 and 2 low, CNT/DLY3 output high |

With the clock at its limits (1.900 to 2.093 kHz, p.26) the lights go out 0.98 to 1.12 s after the last kick, and the reset comes 7.8 to 8.9 s after it. The Ambiq's own watchdog acts at 4 s, so it is first.

## What it cannot do
- If the Ambiq hangs again before its first two kicks, the GreenPAK does not reset it a second time. That is on purpose, or it would interrupt programming. The LEDs stay off and the Ambiq's own watchdog is still there.
- After a watchdog reset the band must kick again within about 3.8 s, or it gets one more reset. Measure the start-up time.
- It cannot see a fault inside the LED driver, only cut its supply.

## Test on the kit, then on the first board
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

**Program it before assembly.** A blank chip may not see 1.8 V signals on its I2C pins.
