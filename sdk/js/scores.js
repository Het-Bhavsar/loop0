// Three daily scores, 0 to 100. Same formulas as the Python SDK. Weights are our own choice and untested.
const clip = (x, lo, hi) => Math.min(hi, Math.max(lo, x));
const spread = (v, floor) => { const m = v.reduce((a, b) => a + b, 0) / v.length; return [m, Math.max(floor, Math.sqrt(v.reduce((a, x) => a + (x - m) ** 2, 0) / v.length))]; };
export function ready(hrv, hrvNights, rest, restNights, asleep, need) {
  if (hrvNights.length < 7 || restNights.length < 7 || Math.min(...hrvNights) <= 0 || hrv <= 0) return null;
  const [m, s] = spread(hrvNights.map(Math.log), 0.08), [r, q] = spread(restNights, 1.5);
  const parts = { start: 60, variability: 14 * clip((Math.log(hrv) - m) / s, -2, 2), restingHeart: -8 * clip((rest - r) / q, -2, 2), sleep: 40 * (Math.min(1, asleep / need) - 0.9) };
  return { score: Math.round(clip(Object.values(parts).reduce((a, b) => a + b), 0, 100)), parts };
}
export function zones(bpm, max) { const z = [0, 0, 0, 0, 0]; for (const b of bpm) if (b >= 0.5 * max) z[Math.min(4, Math.floor((b / max - 0.5) * 10 + 1e-9))]++; return z; }
export const effort = (z) => Math.round(100 * (1 - Math.exp(-z.reduce((a, m, i) => a + (i + 1) * m, 0) / 180)));
export const sleep = (asleep, need, inBed) => inBed ? Math.round(80 * Math.min(1, asleep / need) + 20 * Math.min(1, asleep / inBed)) : null;
/** Splits a log where the time does not go on: the band has started again, or its clock was set back. How the parts lie to each other is not known. */
export function stretches(rec) { const out = []; for (const r of rec) { if (!out.length || r.time < out.at(-1).at(-1).time) out.push([]); out.at(-1).push(r); } return out; }
/** The longest sleep in the minute log (records from sync, oldest first), or null below one hour. Same rules as night() in the Python SDK:
 * the 5 still minutes before the flag are added back, pauses under an hour belong to the night, lying still but awake counts as asleep.
 * A night never reaches over a restart of the band, see stretches(). A start below 1700000000 is seconds since the band started: nobody had told it the time. */
export function night(records, flag = 64, delay = 5, gap = 60) {
  const nights = [];
  for (const rec of stretches(records)) {
    const keep = new Set(); let last = null;
    rec.forEach((r, i) => { if (r.flags & flag) for (let k = i; k >= 0 && r.time - rec[k].time <= 60 * delay + 30; k--) keep.add(k); });
    for (const i of [...keep].sort((a, b) => a - b)) { if (last === null || rec[i].time - last > 60 * gap) nights.push([]); nights.at(-1).push(rec[i]); last = rec[i].time; }
  }
  const n = nights.reduce((a, b) => (b.length > a.length ? b : a), []);
  if (n.length < 60) return null;
  const hrv = n.map((r) => r.rmssd_ms).filter(Boolean).sort((a, b) => a - b), low = [];
  for (let k = 4; k < n.length; k++) { const q = n.slice(k - 4, k + 1); if (q.every((r) => r.hr_x10) && q[4].time - q[0].time < 330) low.push(q.reduce((a, r) => a + r.hr_x10, 0) / 50); }
  return { start: n[0].time, end: n.at(-1).time + 60, asleepMin: n.length, inBedMin: Math.round((n.at(-1).time - n[0].time) / 60) + 1,
    hrvMs: hrv.length ? hrv[hrv.length >> 1] : null, restBpm: low.length ? Math.round(Math.min(...low) * 10) / 10 : null };
}
