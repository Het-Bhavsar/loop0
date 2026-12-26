# What changed

## E8, 26 December 2026

The first version with everything in it: boards, case, firmware, phone app and tests. Nothing has been built yet. All results are from a computer,
apart from the [bench test](README.md#bench-tests) of the light sensor.

### In short

- The band has a **new antenna**, because the metal frame lost nearly all its radio power when the band was wet.
- It **charges the way WHOOP does**, at 13.56 MHz.
- There is a **phone app** for iPhone and Android.
- The band can be **updated over Bluetooth**.
- The boards now fit what real factories say they can make.

### Boards

| Before | Now | Why |
|---|---|---|
| The metal frame was the antenna | A copper strip inside a plastic frame | With a soaked band about 2 % of the power got out. Now 15 % soaked and about a quarter dry, simulated |
| The frame was also the ECG contact | A steel finger pad of its own | The antenna and the ECG no longer share metal |
| Charging coils at a low frequency | 13.56 MHz, new charger, coil and receiver | The same way as WHOOP |
| Main board 0.5 mm thick | 0.8 mm, larger pads on the laser holes | JLCPCB makes 8-layer boards like this from 0.8 mm |
| Flex tails made for the thin main board | The sensor board's and the coil's tail are 0.3 mm longer | The thicker main board lifts the top of the pod. The plug would have missed its socket |
| One resistor per skin contact | A spark clamp first, then two resistors in a row | A strong spark put 476 V on a part made for 100 V. Now 69 V |
| No supply of its own for the radio's clock | A small quiet regulator | Ambiq asks for it |
| Thin power tracks in places | Wider tracks for battery, supply and motor | Less loss and heat |
| Most BOM lines without an order code | Maker and part number on every part, LCSC code on all that LCSC sells | You can buy from the list |
| Four EasyEDA projects | One project, `Loop0.epro2`, with all four boards | Easier to find your way |

Because the skin contacts changed, a qualified person must approve them again.

### Case

- Plastic frame with the antenna strip and the steel finger pad. The pod is 0.3 mm taller.
- New light guides, light windows, lock tab and band tongue as their own files.
- **Drawings** of every main part, as PDF with sizes. No tolerances yet.

### Firmware

New:

- Update over Bluetooth, signed. If the new software fails, the old one comes back by itself.
- Double tap: shows the battery, or stops the alarm.
- The light rests when nobody wears the band, and comes back when you put it on.
- Deep sleep and a slower radio link to save battery.
- Sleep stages and blood oxygen, both as estimates.
- Raw light, motion and ECG stored on the band and sent on request.
- GreenPAK chip file, with a programmer and its tests.
- Both programs now compile for their real chips. **Finished files to flash** for the band, the charger and the GreenPAK, with the commands.

Fixed:

- The charger chip, the motor driver and the light driver stayed awake and drained the battery. They sleep now.
- The band's clock went wrong after 49.7 days without a restart.
- A lost phone would have owned the band for ever. Four double taps on the charger now make the band forget its phone.
- A radio that starts slowly no longer makes the watchdog restart the band.
- If the temperature sensor stops answering, the last reading is no longer shown as if it were new. The band then charges slowly.
- A broken Bluetooth download goes on where it stopped.
- The band charges with 50 mA, set for the chosen battery, and with 10 mA while the charger looks for metal.

### Phone app and SDK

- New app: recovery, strain, pulse, sleep, ECG, blood oxygen, wake-up buzz, export of all data.
- ECG shows the right way up on either wrist, and a steady mains hum is taken out.
- New Dart SDK beside Python and JavaScript. All three give the same numbers.

### Tests and documents

- The whole band runs on a computer, from pairing to an update: 13 stories, and 5 more from the app.
- Simulated: antenna, charging, heat, static electricity, radio noise, and light through the skin.
- The software tests run on GitHub with every change.
- New pages: [start here](docs/start-here.md), [testing](docs/testing.md), [charging](docs/charging.md), [ECG manual](docs/ecg-manual.md), [light path](docs/light-path.md), [blood oxygen](docs/blood-oxygen.md), [sleep and rhythm](docs/sleep-and-rhythm.md).

### Known problems

- A spark onto the USB contact of the charger can go over the limit of one chip.
- Mains hum in the ECG is larger than I want before the app filters it.
- A loose band reads too much oxygen and cannot tell.
- The skin gets warm while charging: about 41 °C in a normal room.

The full list: [open items](docs/open-items.md).

## E7, 25 December 2026

First public version: boards, case, band firmware, protocol, and the Python and JavaScript SDK.
