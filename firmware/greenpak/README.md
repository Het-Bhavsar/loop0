# GreenPAK

`loop0_greenpak.hex` is the chip file for U5, `loop0_greenpak.txt` lists every setting in it. `loop0_greenpak_programmer/` is an Arduino sketch
for any 3.3 V board: it writes the chip, checks it and tests its functions. How to use it: [greenpak.md](../../docs/greenpak.md).

A finished program for the ESP32, without Arduino: [`ready-to-flash`](../ready-to-flash/README.md#greenpak).

`gpak.c` has no hardware in it, so another processor can use it too. Not tried on a real chip yet.
