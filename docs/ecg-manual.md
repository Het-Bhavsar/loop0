# LOOPØ ECG manual
How to take an ECG, how it works, and how to test it on the bench. For the E8 band, 26 Dec 2026.

> **Not on a person yet.** No band has been built, and a qualified person must approve the electrode circuit first. All results here come from a computer. LOOPØ is for research, it is not a medical device, and it does not judge heart rhythm.

## 1. Take an ECG
![Four app screens: start, hands off, recording, saved](images/ecg/steps.png)
*The real app with a made-up signal.*

**Before the first one, and after the band has been empty or restarted:** charge the band once **off your wrist** for a minute, without touching its metal. That is when it learns what "nobody is touching me" looks like. If it only ever charges on your wrist, it will not see your finger.

1. Take the band off its charger and wear it snugly. The steel contacts underneath must touch skin. The steel pad in the long side of the band must not touch your wrist.
2. Sit down, rest that arm on a table, and relax both arms.
3. Open **ECG** in the app and press **Start 30 seconds**. The first time, it asks which wrist wears the band. Keep your other hand away for about three seconds.
4. The app says **Now touch the metal pad**, and the four lights glow softly. Rest one finger of your **other** hand on the steel pad in the long side. You have 10 seconds.
5. Keep still for 30 seconds. Lifting the finger for more than half a second stops the recording, and nothing is saved in the app.
6. Press **Share** for a page for a doctor (PDF) or the numbers (CSV). Recordings stay on the phone until you share them.

**For a cleaner trace:** dry, clean skin and no lotion on the finger. If your skin is very dry, dampen it a little. Move away from chargers and mains cables. Don't talk, and don't press hard: tense muscles show up as fuzz.

## 2. When it does not work
| The app says | Why | Do this |
|---|---|---|
| Take the band off charge | The band never records while power is connected | Slide the charger off |
| The metal is touching skin | The steel pad rests on the wrist that wears the band, or a hand is already on it | Move the band, take your hand off, start again |
| No finger on the metal pad | No touch within 10 seconds | Touch the steel pad itself, not the plastic beside it. If it happens again, charge the band off your wrist for a minute |
| Your finger came off | Lifted for more than half a second | Start again |
| The ECG part doesn't answer | It has not learned the untouched level yet, or the sensor chip is silent | Charge it off your wrist for a minute |
| Saved, but the beats aren't clear enough to count | Movement, dry skin or mains hum | Rest the arm, dampen the skin, move away from cables |

## 3. Read the page
![The PDF page: three lines of ten seconds](images/ecg/page.png)
*A made-up signal, not a person.*

- Each line is 10 seconds. The scale is the usual one for paper: 25 mm a second, 10 mm a millivolt.
- A small square is 0.04 s and 0.1 mV, a large one 0.2 s and 0.5 mV. The step in front of each line is 1 mV high.
- Every tall spike is one heartbeat. The heart rate comes from the middle one of all the gaps between spikes. If the gaps vary too much, the app gives no number.
- It is one lead, between two hands. A hospital ECG has twelve and shows far more.
- **Which way up:** the app shows left arm minus right arm, like a doctor's lead I. The band measures its wrist minus the finger, so on the right wrist the app turns the trace over. If you chose the wrong wrist, open the recording and change it there. The direction still has to be checked on the first board.

## 4. How it works
![Signal path from the heart to the phone](images/ecg/path.png)

Each heartbeat makes a voltage of about a thousandth of a volt across the body. The band measures it between the wrist it sits on and a finger of the other hand, so the heart lies in between.

1. **Contacts.** Steel contact E1 touches the wrist. A steel pad in the long side of the plastic frame takes the finger. A small coil (L5) and a capacitor (C51) keep the radio out of its line.
2. **Protection.** Each contact reaches a spark clamp first (ESD2; D5 at the finger pad). Then its line passes two 249 kΩ resistors in a row (R8 and R3, R9 and R4), and a second clamp (ESD1) sits beside them. If a part fails, that holds the current to about 11 µA at 5.5 V. It does not protect against a short on the skin side of the resistors.
3. **Measuring.** The voltage charges a 470 pF capacitor (C10). The ADPD4100 empties it 250 times a second and counts the charge. One step is about 3.9 µV.
4. **Large offsets.** Skin and metal act like a weak battery. Up to about 30 mV the fine setting is used. Above that the band switches to a coarser one, good to about 450 mV, and the trace gets rougher.
5. **Cleaning.** The firmware removes drift slower than 0.5 Hz. That can also bend the slow parts of the wave, so do not judge the level between beats. The band leaves mains hum in, and the app takes it out, see below.
6. **Touch.** Contact E2 sends a small test signal through two capacitors in a row. The band compares what returns through E1 and the finger pad with the untouched level it learned while charging.
7. **Out.** Samples go to the phone over Bluetooth, and a copy stays in the band's flash memory.

**Mains hum.** The app measures the hum between the beats and takes away that wave. It handles 50 and 60 Hz. If it finds no clear hum, it changes nothing. The saved file always keeps the signal as the band sent it, and the PDF says when hum was taken out.

![Mains hum before and after](images/ecg/hum.png)

## 5. For developers
| | |
|---|---|
| Rate and unit | 250 samples a second, signed 16 bit, 1 µV a step |
| Start | command 4 `ECG_START`, one byte: 5 to 60 seconds. Stop: command 5 |
| Data | event 35 `ECG`, 32 samples each |
| State | event 38 `ECG_STATE`: 1 recording, 2 finished, 3 finger lifted, 4 no finger, 5 charger |
| Refused with | `REFUSED_CHARGING`, `FRAME_ON_SKIN`, `NO_SENSOR`, `BUSY` |
| CSV | `seconds,microvolts,microvolts_without_hum,wrist`: as the band sent it, cleaned, and `left`, `right` or empty. Both signals are wrist minus finger: for `right`, change the sign to get lead I |
| Hum filter | `remove_hum()` in Python, `removeHum()` in Dart. Not in the JavaScript SDK |

```python
async for block in band.ecg(30):      # microvolts, 32 at a time
    samples.extend(block)
print(band.ecg_end)                   # FINISHED, FINGER_LIFTED, NO_FINGER ...
```
Code: `firmware/drivers/adpd4100.c` (measuring and touch), `firmware/core/lp0_core.c` (the sequence), `sdk/`, `app/phone/lib/screens/ecg.dart`.

## 6. Test it on the bench, before any skin
Use an ECG simulator (a box that makes a test heartbeat), the band's own battery, and nothing plugged into the mains.

1. **Contacts to ground and supply:** measure with the power off. No path under 498 kΩ from E1 or the finger pad to the chip.
2. **Fault current:** a qualified person checks it on the real board, with one part shorted at a time.
3. **Size:** feed 1 mV between E1 and the finger pad. The trace should read 1 mV. Write down the error.
4. **Direction:** make E1 positive and choose the left wrist. The spike should point up. With the right wrist it should point down.
5. **Noise:** join E1 and the finger pad and record 30 seconds. The chip's maker gives no figure, so this is the number we need most.
6. **Offset:** add 25, 50, 100 and 300 mV. The band should switch settings and keep recording.
7. **Hum:** touch the band near a mains cable and look for 50 waves a second in the `microvolts` column. They should be gone from `microvolts_without_hum`.
8. **Rate:** set 40, 60, 120 and 180 beats a minute and compare.
9. **Touch level:** the limit of 2,000 counts is a guess. Measure it on dry and damp material and set it again.

## 7. What is known so far
| Simulated or tested on made-up signals | Result |
|---|---|
| Beat height through dry skin (500 kΩ contact) | 94 % of the true height; 84 % at 2 MΩ |
| Heart rate from 45 to 180 beats a minute | at most 0.71 beats a minute off |
| 50 Hz hum in one assumed room | about 260 µV on a beat of 1000 µV before the filter |
| Hum left after the filter, 48 cases: 45 to 180 beats a minute, 49.6 to 60 Hz, 20 to 400 µV | at most 7 % |
| Real noise, real skin, comparison with a clinical ECG | **not measured** |

**Still to do:** the electrode approval (parts, order and layout are new on E8), and learning the untouched level without needing a charge off the wrist.
