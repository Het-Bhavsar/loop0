# Charger pack firmware
For the CH32V003 (U4) that runs the ST25R3916B transmitter (U1) at 13.56 MHz.

**The logic is tested on a computer and the image compiles: 4,404 bytes of 16 KB. It has never run on hardware.**

## Flash
A finished file and the commands are in [`ready-to-flash`](../ready-to-flash/README.md#charger).

## Build
`make test` runs the tests. For the chip you need a RISC-V GCC (`riscv64-unknown-elf`, rv32ec) and [ch32fun](https://github.com/cnlohr/ch32fun), commit b28d285:

```bash
make firmware CH32FUN=/path/to/ch32fun/ch32fun
```

It writes `build/loop0_charger.bin` and `.hex`. SWIO is PD1. Pin 1 (PD7) drives the error light, so set the option "NRST as GPIO" once: `minichlink -D`.

## What it does
1. Press the button or slide the pack on: booster on, transmitter on at its lowest drive.
2. After 1 to 2 s it compares the current with the table. Too much for the voltage on the coil means metal, too little load means no band: field off.
3. It then raises or lowers the drive (3.6, 4.2, 4.8, 5.1 V) by the current it measures. There is no message back from the band.
4. Current near the starting level for 5 minutes means full: field off, a short top-up after 2 hours. Longest charge 4 hours, 3 tries after a fault.

## Know this before you rely on it
- **Metal** below about 0.2 to 0.4 W of heating is not detected (simulated, depends on the gap). Metal that slips in later is only caught by the overload limit.
- The band must draw little while the pack looks for metal. Its firmware does: motor, lights and memory wait for 3.5 s, and charging stays at 10 mA.
- Every limit in `src/link_table.h` is simulated. Measure them on the first real pack and band.
- The coil has no temperature sensor.

`src/charger_sm.c` decides and has no hardware in it. `src/main.c` has the pins, I2C and measuring.
