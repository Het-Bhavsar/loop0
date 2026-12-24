"""Three daily scores, 0 to 100. The formulas are open and short on purpose.
The weights are our own choice. They have not been tested against any health outcome."""
from math import exp, log
def _spread(v, floor):
    m = sum(v) / len(v)
    return m, max(floor, (sum((x - m) ** 2 for x in v) / len(v)) ** 0.5)
def _clip(x, lo, hi):
    return min(hi, max(lo, x))
def ready(hrv_ms, hrv_nights, rest_bpm, rest_nights, asleep_min, need_min):
    """How rested you look against your own last nights. None until there are 7 nights.
    Returns (score, parts): the parts add up to the score before rounding and limits."""
    if len(hrv_nights) < 7 or len(rest_nights) < 7 or min(hrv_nights) <= 0 or hrv_ms <= 0:
        return None
    m, s = _spread([log(x) for x in hrv_nights], 0.08)
    r, q = _spread(rest_nights, 1.5)
    parts = {"start": 60.0,
             "variability": 14 * _clip((log(hrv_ms) - m) / s, -2, 2),
             "resting_heart": -8 * _clip((rest_bpm - r) / q, -2, 2),
             "sleep": 40 * (min(1.0, asleep_min / need_min) - 0.9)}
    return round(_clip(sum(parts.values()), 0, 100)), parts
def zones(bpm_per_minute, max_bpm):
    """Minutes at 50-60, 60-70, 70-80, 80-90 and 90-100% of the highest heart rate."""
    z = [0] * 5
    for b in bpm_per_minute:
        if b >= 0.5 * max_bpm:
            z[min(4, int((b / max_bpm - 0.5) * 10 + 1e-9))] += 1
    return z
def effort(z):
    """Zone minutes weighted 1 to 5 (Edwards' method), then bent so 100 is never quite reached."""
    return round(100 * (1 - exp(-sum((i + 1) * m for i, m in enumerate(z)) / 180)))
def sleep(asleep_min, need_min, in_bed_min):
    """80 points for length, 20 for how much of the time in bed was asleep."""
    return round(80 * min(1.0, asleep_min / need_min) + 20 * min(1.0, asleep_min / in_bed_min)) if in_bed_min else None
def night(records, asleep_flag=64, delay_min=5, gap_min=60):
    """The longest sleep in the minute log (LogRecord objects, oldest first), or None below one hour.
    The band marks a minute as asleep once the arm has been still for 5 minutes, so those 5 are added back.
    Pauses shorter than an hour belong to the same night. Lying still but awake counts as asleep.
    hrv_ms is the middle value of the good minutes; rest_bpm the lowest average of 5 minutes in a row. None if there are none."""
    keep = set()
    for i, r in enumerate(records):
        if r.flags & asleep_flag:
            k = i
            while k >= 0 and r.time - records[k].time <= 60 * delay_min + 30:
                keep.add(k)
                k -= 1
    if not keep:
        return None
    idx, nights = sorted(keep), []
    for i in idx:
        if nights and records[i].time - records[nights[-1][-1]].time <= 60 * gap_min:
            nights[-1].append(i)
        else:
            nights.append([i])
    n = max(nights, key=len)
    if len(n) < 60:
        return None
    hrv = sorted(records[i].rmssd_ms for i in n if records[i].rmssd_ms)
    low = [sum(records[i].hr_x10 for i in q) / 50 for q in zip(n, n[1:], n[2:], n[3:], n[4:]) if all(records[i].hr_x10 for i in q) and records[q[4]].time - records[q[0]].time < 330]
    return {"start": records[n[0]].time, "end": records[n[-1]].time + 60, "asleep_min": len(n),
            "in_bed_min": round((records[n[-1]].time - records[n[0]].time) / 60) + 1,
            "hrv_ms": hrv[len(hrv) // 2] if hrv else None, "rest_bpm": round(min(low), 1) if low else None}
