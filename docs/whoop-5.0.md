# LOOPØ next to the WHOOP 5.0 and MG

"Designed" means drawn or programmed and checked on a computer. Nothing has been built, and the firmware compiles but has not run on the chip.

<p align="center"><img src="images/sketches/boards-side-by-side.png" alt="Both main boards drawn to one scale" width="100%"></p>

## Feature by feature

| Feature | WHOOP | LOOPØ | What is left |
|---|---|---|---|
| **Sensing** | | | |
| Pulse, five LEDs and four photodiodes | Yes | Designed, same layout | Ordinary 0603 LEDs, not proven for pulse |
| Heart-rate variability | Yes | In the firmware, once a minute, with Ambiq's open code ([signals.md](signals.md)) | Test on people |
| Blood oxygen | Yes, in sleep | On request, 35 s, shown as an estimate. Not during sleep | Needs a calibration study before the number means anything ([blood-oxygen.md](blood-oxygen.md)) |
| Skin temperature | Yes | In the firmware | Check on skin |
| Breathing rate | Yes | **No** | Can come from the stored pulse signal, in the app |
| Motion, steps | Yes | In the firmware, now 100 readings a second | Test on people |
| Motion noise taken out of the pulse | Yes, method not public | adaptive filter | Test on people. It fails when the arm swings at the pulse rate |
| Time asleep | Yes | from a still arm with a pulse | Lying awake without moving counts as asleep |
| ECG | MG only | Designed: skin contacts and a steel pad in the side | **Electrode circuit needs approval by a qualified person** |
| Blood pressure estimate | MG only | **No, on purpose** | It would be a medical claim |
| **Charging** | | | |
| Slide-on charger, worn while charging | Yes | Designed: own board, case and firmware | Tune the coil, test the hold |
| Charges without contact, no open metal pads | Yes, 13.56 MHz | Designed, 13.56 MHz as well | Simulated: 39 % of the energy from the pack's cell reaches the band ([charging.md](charging.md)). Radio rules not checked in a lab |
| USB-C on the pack | Yes | Designed | |
| Level lights on the pack, light while charging, light when full | Yes | Four green, one green, one red | Show on one side only |
| Pack level in the app | Yes | **No** | Our pack has no Bluetooth |
| Warning in the app when charging does not work | Yes | Yes, after 30 minutes without a gain | |
| No ECG while charging | Yes | In the firmware: refused | |
| Charges only from 0 to 35 C | Yes | Hardware limits it, by the charger chip and a sensor on the board | The sensor feels the board, not the cell itself |
| Wakes an empty band | Yes | By the charger chip | Try it |
| **Battery** | | | |
| 14 days | Yes | **About 12 days by calculation, 8 at worst. Not measured** | 120 mAh cell. Deep sleep never ran on a chip |
| **Alerts** | | | |
| Vibration | Yes | Designed, round motor as in WHOOP | |
| Wake-up alarm at a time | Yes | `ALARM`, up to 8 days ahead, rings for a minute | The band forgets it after a reset. The app sends it again |
| Alarm by sleep goal or by recovery | Yes | **No** | The app would have to do it |
| Double tap to stop the alarm or show the battery | Yes | In the firmware, simulated | Tune how hard to tap on a real band |
| Buzz when the effort target is reached | Yes | **No** | The app can send `HAPTIC` |
| Status lights on the band | Yes | Four lights: battery, charging, pairing, ECG, low | |
| **Radio and memory** | | | |
| Heart rate to gym machines and watches | Yes | In the firmware: standard Bluetooth heart rate | |
| Days of data without a phone | About 14 | About 23 days of raw signals, by calculation | Counted, not run |
| Raw signals for the user | **No** | Yes, in all three SDKs | |
| Update over Bluetooth | Yes | **Written, tested on a computer, not yet over a radio** | |
| Restart from the phone | Yes | **No** | Small job |
| NFC | A second antenna, use not public | **No** | |
| GPS, microphone, screen | No | No | |
| **Body** | | | |
| Pod size | 34.7 x 24 x 10.6 mm | 37.6 x 24.8 x 10.4 mm. With the frame 43.3 x 25 mm, and 11.6 mm to the top of the knit | 2.9 mm longer. We do not know if WHOOP's 10.6 mm counts its knit |
| Weight | About 26.5 g with band | About 21 g with the knit, by calculation | Weigh one |
| Waterproof | 10 m for 2 hours | **Not proven** | Seal test |
| Band change | Slides off, hook, fold-over clasp | Our own lock, knit loop without a clasp | |
| Wear on arm or in clothing | Yes | **No** accessory | A sewn pocket would do |
| **App** | | | |
| Recovery, strain, sleep | Yes | Ready, Effort, Sleep: open formulas | Not tested against health outcomes |
| Sleep stages | Yes | Yes, a rough estimate | 63 of 100 minutes match a sleep lab, on another watch's recordings ([sleep-and-rhythm.md](sleep-and-rhythm.md)) |
| Health age, coach, journal | Yes | **No** | |
| Membership | Needed | None | |

## Part by part, main board

Millimetres from the top left corner, seen from the front. WHOOP's side was measured from the photos in its public FCC filing and is
good to about 0.3 mm. Ours comes from EasyEDA. Same place does not mean same circuit.

| WHOOP part | WHOOP x, y | Ours | Our x, y | Apart | Note |
|---|---|---|---|---|---|
| processor | 3.75, 21.45 | U1 | 4.12, 21.45 | 0.37 | same chip family |
| motion sensor | 11.20, 17.85 | U3 | 11.20, 18.02 | 0.17 |  |
| sensor plug | 12.30, 22.15 | J1 | 12.40, 22.20 | 0.11 | 20 contacts, WHOOP has 24 |
| memory on the right arm | 16.00, 4.55 | U6 | 15.95, 4.60 | 0.07 |  |
| NAND memory, back | 4.80, 21.70 | U7 | 4.80, 21.70 | 0.00 |  |
| large part, right edge | 15.50, 18.40 | U5 | 15.50, 18.55 | 0.15 | ours is the GreenPAK |
| crystal by the processor | 7.50, 19.80 | Y1 | 8.00, 19.75 | 0.50 | 0.5 mm to the right, or it would touch the processor |
| small crystal | 4.30, 18.05 | Y2 | 4.29, 18.05 | 0.01 |  |
| inductor by the processor | 7.30, 23.15 | L2 | 7.30, 23.15 | 0.00 |  |
| inductor above the processor | 1.60, 17.80 | L1 | 1.60, 17.75 | 0.05 |  |
| inductor on the left arm | 1.60, 2.60 | L4 | 1.10, 2.35 | 0.56 | our boost chip beside it is wider |
| chip on the left arm | 3.85, 2.15 | U10 | 3.45, 2.77 | 0.74 | 2.5 mm wide, WHOOP's is 1.4 |
| battery plug | 2.20, 8.45 | J2 | 2.20, 8.55 | 0.10 | solder pads: no plug this small fits our cell |
| chip by the battery plug | 4.30, 9.00 | U8 | 4.30, 9.02 | 0.02 |  |
| long part above the converter | 5.40, 13.05 | L3 | 5.40, 12.88 | 0.17 |  |
| ball-grid chip in the middle | 6.20, 14.80 | U9 | 6.20, 14.80 | 0.00 |  |
| round chip by the motion sensor | 8.10, 17.85 | U16 | 8.16, 17.85 | 0.06 |  |
| chip bottom right | 17.10, 25.60 | U11 | 17.10, 25.40 | 0.20 |  |
| chip on the right edge, upper | 17.40, 10.60 | U13 | 17.40, 10.60 | 0.00 |  |
| chip on the right edge, middle | 17.60, 15.60 | U12 | 17.35, 15.60 | 0.25 |  |
| chip on the right edge, lower | 17.70, 17.10 | - | - | - | a capacitor of ours stands there |
| chip by the large part | 13.35, 18.40 | - | - | - | a capacitor of ours stands there |
| empty 52-pad footprint | 12.95, 12.65 | XL1 | 12.84, 12.76 | 0.16 | empty on both boards |
| cap left of the U, 1 | 1.30, 0.65 | D1 | 1.30, 0.65 | 0.00 | ours is a light |
| cap left of the U, 2 | 3.80, 0.50 | D2 | 3.80, 0.65 | 0.15 | ours is a light |
| gold pad, left arm | 4.30, 6.30 | XG1 | 4.30, 6.30 | 0.00 |  |
| gold pad, left edge | 0.80, 14.85 | XG2 | 0.85, 14.85 | 0.05 |  |
| gold pad by the logo | 15.20, 25.10 | XG3 | 15.20, 25.10 | 0.00 |  |
| antenna spring, outer | 1.70, 26.45 | TP8 | 1.70, 26.85 | 0.40 | flat pad, the arms of our antenna strip press on it |
| antenna spring, inner | 3.25, 26.45 | TP7 | 3.25, 25.85 | 0.60 | flat pad, the arms of our antenna strip press on it |

Of the 84 small parts and empty pads on the front of WHOOP's board, 57 have one of ours within 0.5 mm. To get the same picture, our board also
has 56 bare lands (15 on the front, 41 on the back). They sit on ground, carry no part and do nothing.

## Why LOOPØ is longer

Both main boards are 27.7 mm long. WHOOP's pod adds 7.0 mm for its two ends, ours 9.9 mm: 5.6 mm at the light end, where two screws and the bent light guides
sit past the board, and 4.3 mm at the strap end, where the tail of the sensor board folds up. The frame adds another 5.7 mm with its rail tips and the bar of the band
lock. Glue in place of the screws and a shorter lock bar are the first things to try.

## Motion and light, how often

- **Light:** WHOOP says it reads its sensors 26 times a second. Others measured 25 light readings a second over Bluetooth. Ours: 25.
- **Motion:** a WHOOP 5.0 sends 100 readings a second on request. Ours: 100.
- **Motion chip:** the published teardown names a six-axis TDK sensor. That it is the ICM-45686, the one used here, comes from reverse engineering by others.
- **How WHOOP takes motion out of the pulse** is not public. Our way is in [signals.md](signals.md).

## Sources

- [WHOOP 5.0 internal photos, FCC ID 2AJ2X-WG50](https://fccid.io/2AJ2X-WG50/Internal-Photos/STC-2-WG50-Internal-Photos-8261117)
- [WHOOP charger internal photos, FCC ID 2AJ2X-WB50](https://fccid.io/2AJ2X-WB50/Internal-Photos/STC-2-WB50-Internal-Photos-8260950)
- [TechInsights teardown, Electronics360](https://electronics360.globalspec.com/article/23159/techinsights-teardown-whoop-5-0)
- [WHOOP's size table](https://support.whoop.com/s/article/Unlock-New-with-WHOOP-5-0) and [launch announcement](https://www.businesswire.com/news/home/20250508546933/en/WHOOP-Unveils-WHOOP-5.0-and-WHOOP-MG-Powerful-New-Devices-with-Breakthrough-Health-and-Longevity-Features)
- Work by others on its Bluetooth data: [noop](https://github.com/ryanbr/noop/pull/1709), [wearable5.0](https://github.com/LeonardSEO/wearable5.0/blob/HEAD/FINDINGS.md), [whoopsi](https://github.com/chukfinley/whoopsi)

WHOOP is a trademark of WHOOP, Inc. LOOPØ is not linked to WHOOP or approved by it.
