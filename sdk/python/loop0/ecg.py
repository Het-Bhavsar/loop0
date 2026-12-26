"""Takes mains hum (50 or 60 Hz) out of an ECG recording. The band always sends the untouched signal; use this on a copy.

The hum is a steady wave, a heartbeat is not. So its size and phase are measured between the beats, over about a second around every sample, and that wave is taken away. A common notch filter
would ring after every sharp spike. A recording without clear hum comes back exactly as it was. Tried on made-up signals only."""
import math
from dataclasses import dataclass

@dataclass
class CleanEcg:
    microvolts: list
    mains_hz: "int | None"   # 50 or 60, or None: no clear hum, nothing changed
    hum_uv: float            # height of the hum, zero to top

def _fit(d, w, f, hz):
    """the wave of frequency f that fits d best around every sample, where w says which samples count. Returns wave, height"""
    n = len(d); k = 2 * math.pi * f / hz; half = hz // 2; co = [math.cos(k * i) for i in range(n)]; si = [math.sin(k * i) for i in range(n)]; out = [0.] * n; size = [0.] * n
    cc = cs = ss = dc = ds = 0.; a = b = 0
    for i in range(n):
        while b < n and b <= i + half:
            if w[b]: c, s, v = co[b], si[b], d[b]; cc += c * c; cs += c * s; ss += s * s; dc += v * c; ds += v * s
            b += 1
        while a < i - half:
            if w[a]: c, s, v = co[a], si[a], d[a]; cc -= c * c; cs -= c * s; ss -= s * s; dc -= v * c; ds -= v * s
            a += 1
        det = cc * ss - cs * cs
        if det > 25: p, q = (dc * ss - ds * cs) / det, (ds * cc - dc * cs) / det; out[i] = p * co[i] + q * si[i]; size[i] = math.sqrt(p * p + q * q)
    return out, size

def _quiet(r, known):
    """true where nothing but hum and noise is seen: not on a beat, nor within 4 samples of one"""
    n = len(r); z = sorted(abs(x) for x, k in zip(r, known) if k); lim = 4.5 * z[len(z) // 2] + 1; w = list(known)
    for i, x in enumerate(r):
        if known[i] and abs(x) > lim:
            for j in range(max(0, i - 4), min(n, i + 5)): w[j] = False
    return w

def _try(d, known, f, hz, rounds):
    w = known; m, z = [], []
    for _ in range(rounds): m, z = _fit(d, w, f, hz); r = [a - b for a, b in zip(d, m)]; w = _quiet(r, known)
    u = [x for x, ok in zip(r, w) if ok]; return (math.sqrt(sum(x * x for x in u) / len(u)) if u else math.inf), f, m, z

def remove_hum(uv, hz=250):
    """uv: microvolts, hz of them a second. Needs 2 seconds or more. None = a sample that was lost (EcgBlock.missing): it keeps its place in time and stays None"""
    uv = list(uv); n = len(uv); ok = [v is not None for v in uv]
    if sum(ok) < 2 * hz: return CleanEcg(uv, None, 0.)
    use = [ok[i] and (i == 0 or ok[i - 1]) and (i == n - 1 or ok[i + 1]) for i in range(n)]
    d = [0.] + [float(uv[i + 1] - 2 * uv[i] + uv[i - 1]) if use[i] else 0. for i in range(1, n - 1)] + [0.]      # drift and slow waves go, hum stays
    best = min((_try(d, use, c + s / 4, hz, 2) for c in (50, 60) for s in range(-4, 5)), key=lambda t: t[0])
    left, f, m, z = min((_try(d, use, best[1] + s / 20, hz, 3) for s in (-2, -1, 0, 1, 2)), key=lambda t: t[0]); g = 2 - 2 * math.cos(2 * math.pi * f / hz); mains = 50 if f < 55 else 60
    z = sorted(x for x, k in zip(z, ok) if k); top = z[len(z) * 4 // 5]; part = [x for x in z if x > top / 2]; a = part[len(part) // 2] / g if part else 0.      # hum may come and go: its size where it is there
    if a < 8 or a < .3 * left / 2.45: return CleanEcg(uv, None, a)      # 2.45: what the second difference makes of plain noise
    return CleanEcg([None if x is None else round(x + y / g) for x, y in zip(uv, m)], mains, a)
