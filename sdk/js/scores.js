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
/** The longest sleep in the minute log (records from sync, oldest first), or null below one hour. Same rules as night() in the Python SDK:
 * the 5 still minutes before the flag are added back, pauses under an hour belong to the night, lying still but awake counts as asleep. */
export function night(rec, flag = 64, delay = 5, gap = 60) {
  const keep = new Set();
  rec.forEach((r, i) => { if (r.flags & flag) for (let k = i; k >= 0 && r.time - rec[k].time <= 60 * delay + 30; k--) keep.add(k); });
  const nights = [];
  for (const i of [...keep].sort((a, b) => a - b)) { const n = nights.at(-1); if (n && rec[i].time - rec[n.at(-1)].time <= 60 * gap) n.push(i); else nights.push([i]); }
  const n = nights.reduce((a, b) => (b.length > a.length ? b : a), []);
  if (n.length < 60) return null;
  const hrv = n.map((i) => rec[i].rmssd_ms).filter(Boolean).sort((a, b) => a - b), low = [];
  for (let k = 4; k < n.length; k++) { const q = n.slice(k - 4, k + 1); if (q.every((i) => rec[i].hr_x10) && rec[q[4]].time - rec[q[0]].time < 330) low.push(q.reduce((a, i) => a + rec[i].hr_x10, 0) / 50); }
  return { start: rec[n[0]].time, end: rec[n.at(-1)].time + 60, asleepMin: n.length, inBedMin: Math.round((rec[n.at(-1)].time - rec[n[0]].time) / 60) + 1,
    hrvMs: hrv.length ? hrv[hrv.length >> 1] : null, restBpm: low.length ? Math.round(Math.min(...low) * 10) / 10 : null };
}
