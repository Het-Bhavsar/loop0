# Ambiq nsx-physiokit, five of its eleven modules, not changed
From https://github.com/AmbiqAI/nsx-physiokit, commit 17ac957 (9 Aug 2026), version 0.1.0. BSD-3-Clause, see LICENSE and NOTICE.
`SHA256SUMS` lets the tests prove that nothing here was edited. Our own code around it is `core/lp0_health.c`.
It needs Arm's CMSIS-DSP (Apache-2.0). On the band, Zephyr brings it. Host tests use the small stand-in in `tests/host_dsp`.

**Ambiq's own limits (its docs/compatibility.md):** checked by compiling only, never run on a board, and not declared for Zephyr.

**Faults we found by reading it, and work around without editing it:**
| Where | What happens | What we do |
|---|---|---|
| `pk_imu_compute_enmo_f32` | Takes 1 off before the square root, not after. Below 1 g it returns "not a number" | Not used. ENMO is worked out in `lp0_health.c` |
| `pk_ppg_compute_rr_intervals` | Fewer than 2 beats: reads and writes outside the array. Also repeats the last interval, which lowers HRV | Not called below 12 beats; the repeated one is left out |
| `pk_ppg_find_peaks_f32` | Beats land on whole samples: 40 ms steps at 25 Hz | Each beat is placed between samples with a parabola, then given to Ambiq's code in ms |
| `pk_ppg_compute_heart_rate_from_rr_intervals` | Wants a 32-bit mask; Ambiq's own filter makes an 8-bit one. Returns beats per second | Not used. Rate comes from the mean interval |
