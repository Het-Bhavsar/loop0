// Takes mains hum (50 or 60 Hz) out of an ECG recording. The band always sends the untouched signal; use this on a copy.
// The hum is a steady wave, a heartbeat is not. So its size and phase are measured between the beats, over about a second around every sample, and that wave is taken away.
// The same arithmetic as loop0/ecg.py and the Dart SDK, checked against ../ecg_hum.json. Tried on made-up signals only.
const round = (x) => (x < 0 ? -Math.round(-x) : Math.round(x)), sorted = (v) => Float64Array.from(v).sort();

/** The wave of frequency f that fits d best around every sample, leaving the beats out. known: which samples count at all. */
function fit(d, known, f, hz, rounds) {
  const n = d.length, k = (2 * Math.PI * f) / hz, half = Math.floor(hz / 2), wave = new Float64Array(n), size = new Float64Array(n), rest = new Float64Array(n);
  const co = Float64Array.from(d, (_, i) => Math.cos(k * i)), si = Float64Array.from(d, (_, i) => Math.sin(k * i)); let use = known;
  for (let round = 0; round < rounds; round++) {
    let cc = 0, cs = 0, ss = 0, dc = 0, ds = 0, a = 0, b = 0;
    const add = (j, s) => { if (!use[j]) return; cc += s * co[j] * co[j]; cs += s * co[j] * si[j]; ss += s * si[j] * si[j]; dc += s * d[j] * co[j]; ds += s * d[j] * si[j]; };
    for (let i = 0; i < n; i++) {
      while (b < n && b <= i + half) add(b++, 1);
      while (a < i - half) add(a++, -1);
      const det = cc * ss - cs * cs, p = det > 25 ? (dc * ss - ds * cs) / det : 0, q = det > 25 ? (ds * cc - dc * cs) / det : 0;
      wave[i] = p * co[i] + q * si[i]; size[i] = Math.sqrt(p * p + q * q); rest[i] = d[i] - wave[i];
    }
    // a beat, and 4 samples on both sides of it, says nothing about the hum
    const z = sorted(rest.filter((_, i) => known[i]).map(Math.abs)), limit = 4.5 * z[z.length >> 1] + 1;
    use = [...known];
    rest.forEach((x, i) => { if (known[i] && Math.abs(x) > limit) use.fill(false, Math.max(0, i - 4), i + 5); });
  }
  const u = rest.filter((_, i) => use[i]);
  return { f, wave, size, left: u.length ? Math.sqrt(u.reduce((a, x) => a + x * x, 0) / u.length) : Infinity };
}

/** uv: microvolts, hz of them a second, at least 2 seconds. null = a sample that was lost (see `missing` of an 'ecg' event): it keeps its place in time and stays null.
 * Returns { microvolts, mainsHz, humUv }. mainsHz is 50, 60, or null: no clear hum, nothing changed. */
export function removeHum(uv, hz = 250) {
  uv = [...uv]; const n = uv.length, ok = uv.map((v) => v !== null), count = ok.filter(Boolean).length;
  if (count < 2 * hz) return { microvolts: uv, mainsHz: null, humUv: 0 };
  const use = ok.map((v, i) => v && (i === 0 || ok[i - 1]) && (i === n - 1 || ok[i + 1]));
  const d = uv.map((v, i) => (i === 0 || i === n - 1 || !use[i] ? 0 : uv[i + 1] - 2 * v + uv[i - 1])); // drift and slow waves go, hum stays
  const least = (all) => all.reduce((a, b) => (b.left < a.left ? b : a));
  const rough = least([50, 60].flatMap((c) => [-4, -3, -2, -1, 0, 1, 2, 3, 4].map((s) => fit(d, use, c + s / 4, hz, 2))));
  const best = least([-2, -1, 0, 1, 2].map((s) => fit(d, use, rough.f + s / 20, hz, 3)));
  const g = 2 - 2 * Math.cos((2 * Math.PI * best.f) / hz), z = sorted(best.size.filter((_, i) => ok[i])), top = z[Math.floor((count * 4) / 5)], part = z.filter((x) => x > top / 2);
  const a = part.length ? part[part.length >> 1] / g : 0; // hum may come and go: its size where it is there
  if (a < 8 || a < (0.3 * best.left) / 2.45) return { microvolts: uv, mainsHz: null, humUv: a }; // 2.45: what the second difference makes of plain noise
  return { microvolts: uv.map((v, i) => (v === null ? null : round(v + best.wave[i] / g))), mainsHz: best.f < 55 ? 50 : 60, humUv: a };
}
