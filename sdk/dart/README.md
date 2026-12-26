# loop0 for Dart
Protocol, connection, log download and score formulas in plain Dart, without a Bluetooth library: you give it two functions, one that sends a frame and one that receives.

`lib/src/update.dart` sends new firmware to a band that runs MCUboot and Zephyr's MCUmgr (SMP version 2). It needs a second pair of functions, for the update service.

`lib/src/protocol.dart` is written by `protocol/generate.py`. Do not edit it by hand.

Tests need the simulated band: `make -C ../../firmware/tests sim`, then `dart test`.
