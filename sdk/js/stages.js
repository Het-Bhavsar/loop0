// Estimates sleep stages from the minute log. A rough estimate: on 28 people it had never seen, 63 of 100 minutes matched a sleep lab, and calling every minute light would match 57.
// Learned from Apple Watch recordings, never tried on a LOOPØ band. Same rules as stages() in the Python and Dart SDKs. How it was trained and how good it is: docs/sleep-and-rhythm.md.
import { Flag } from './protocol.js';
import { night, stretches } from './scores.js';
import { B, T, W } from './sleep_model.js';
export const Stage = { AWAKE: 0, LIGHT: 1, DEEP: 2, REM: 3 };
const sum = (v) => v.reduce((a, b) => a + b, 0), mean = (v) => sum(v) / v.length;
const sd = (v) => { const m = mean(v); return Math.sqrt(sum(v.map((a) => (a - m) ** 2)) / v.length); };
const pct = (s, p) => { const q = p * (s.length - 1), a = Math.floor(q); return s[a] + (q - a) * (s[Math.min(a + 1, s.length - 1)] - s[a]); };
const win = (x, w, f) => x.map((_, i) => f(Array.from({ length: 2 * w + 1 }, (_, j) => x[Math.min(x.length - 1, Math.max(0, i - w + j))])));
const log = (v, c) => v.map((a) => Math.log(a + c)), norm = (v) => { const t = sum(v); return v.map((a) => a / t); };

/** One stage (0 awake, 1 light, 2 deep, 3 REM) for every minute in bed of n, the result of night() on the same records. Null without a night, or when the pulse is missing in more than 4 of 10 minutes. */
export function stages(records, n = night(records)) {
  if (!n) return null;
  const part = stretches(records).find((p) => p.some((r) => r.time === n.start) && p.some((r) => r.time === n.end - 60)); // after a restart the same times may come twice
  if (!part) return null;
  const rec = part.filter((r) => r.time >= n.start && r.time < n.end), size = n.inBedMin, kept = new Set();
  rec.forEach((r, i) => { if (r.flags & Flag.ASLEEP) for (let k = i; k >= 0 && r.time - rec[k].time <= 330; k--) kept.add(k); });
  const hr10 = Array(size).fill(0), mv = Array(size).fill(0), up = Array(size).fill(1); // minutes the band missed stay empty and count as awake
  rec.forEach((r, i) => { const j = Math.min(size - 1, Math.floor((r.time - n.start) / 60 + 0.5)); hr10[j] = r.hr_x10; mv[j] = r.flags & Flag.MOVING ? 1 : 0; if (kept.has(i)) up[j] = 0; });
  const have = hr10.flatMap((v, i) => (v ? [i] : []));
  if (have.length < 0.6 * size) return null;
  let k = 0;
  const hr = hr10.map((_, i) => { // a missing pulse: a straight line between the neighbours
    while (k + 1 < have.length && have[k + 1] <= i) k++;
    const a = have[k], b = have[Math.min(k + 1, have.length - 1)];
    return (i <= a || a === b ? hr10[a] : hr10[a] + ((hr10[b] - hr10[a]) * (i - a)) / (b - a)) / 10;
  });
  const s = [...hr].sort((a, b) => a - b), mid = pct(s, 0.5), spread = Math.max(2, pct(s, 0.75) - pct(s, 0.25));
  const z = hr.map((v) => Math.min(4, Math.max(-4, (v - mid) / spread))), step = hr.map((v, i) => Math.abs(v - hr[Math.max(0, i - 1)])), hours = (f) => hr.map((_, i) => f(i / 60));
  const f = [z, ...[2, 7, 20].map((w) => win(z, w, mean)), ...[2, 5, 12].map((w) => log(win(hr, w, sd), 0.3)), log(win(step, 4, mean), 0.2),
    mv, win(mv, 1, (v) => Math.max(...v)), ...[3, 10, 20].map((w) => win(mv, w, mean)), hours((t) => Math.min(t, 8) / 4), hours((t) => Math.exp(-3 * t)),
    hours((t) => Math.sin((2 * Math.PI * t) / 1.5)), hours((t) => Math.cos((2 * Math.PI * t) / 1.5)), up, win(up, 3, mean)];
  // how well each stage fits each minute, then the whole night at once, forwards and backwards
  const p = hr.map((_, i) => { const v = W.map((w, c) => B[c] + sum(w.map((a, q) => a * f[q][i]))), top = Math.max(...v); return v.map((a) => Math.exp(0.5 * (a - top))); });
  const fw = [norm([0.45, 0.53, 0.01, 0.01].map((a, c) => a * p[0][c]))], out = Array(size).fill(Stage.AWAKE);
  for (let i = 1; i < size; i++) fw.push(norm(p[i].map((a, c) => a * sum(fw[i - 1].map((b, q) => b * T[q][c])))));
  for (let i = size - 1, bw = [1, 1, 1, 1]; i >= 0; i--) {
    if (!up[i]) out[i] = [Stage.LIGHT, Stage.DEEP, Stage.REM].reduce((a, b) => (fw[i][b] * bw[b] > fw[i][a] * bw[a] ? b : a));
    bw = norm(T.map((row) => sum(row.map((a, c) => a * p[i][c] * bw[c]))));
  }
  return out;
}
