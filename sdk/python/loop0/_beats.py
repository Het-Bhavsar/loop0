"""Finds the beats in one ECG recording and measures them. Plain Python; rhythm.py uses it, and the same code made the numbers its model was trained on."""
import math

NAMES = ("beats", "rate", "rr_cv", "rmssd", "med_step", "steps_over_10", "turning", "early", "late", "rr_entropy", "step_entropy", "rr_follow", "regular_run", "rr_range", "shape_mid", "shape_low", "p_size", "p_same",
         "p_peak_at", "qrs_width", "t_size", "quiet_noise", "fast_noise", "height", "height_spread", "drift", "flat", "wave_4_9", "beat_gap", "seconds")

def _mean(x, w):
    """moving average over 2 w + 1 samples"""
    n = len(x); s = [0.]; o = []
    for v in x: s.append(s[-1] + v)
    for i in range(n): a, b = max(0, i - w), min(n, i + w + 1); o.append((s[b] - s[a]) / (b - a))
    return o
def _mid(x): s = sorted(x); return s[len(s) // 2] if s else 0.
def _pct(x, p): s = sorted(x); return s[min(len(s) - 1, int(p * len(s)))] if s else 0.
def _corr(a, b):
    n = len(a); ma, mb = sum(a) / n, sum(b) / n; p = q = r = 0.
    for x, y in zip(a, b): x -= ma; y -= mb; p += x * y; q += x * x; r += y * y
    return p / math.sqrt(q * r) if q > 0 and r > 0 else 0.
def _entropy(x, step):
    c = {}
    for v in x: k = math.floor(v / step); c[k] = c.get(k, 0) + 1
    return -sum(v / len(x) * math.log(v / len(x)) for v in c.values())

def beats(uv, hz=250):
    """(sample numbers of the beats, the signal without drift)"""
    n = len(uv); base = _mean(_mean(uv, hz // 4), hz // 4); x = _mean([a - b for a, b in zip(uv, base)], 1); k = max(1, hz // 60)
    e = _mean([0.] * k + [(x[i + k] - x[i - k]) ** 2 for i in range(k, n - k)] + [0.] * k, hz // 25)
    top = [max(e[i:i + hz]) for i in range(0, n - hz // 2, hz)]
    if not top: return [], x
    whole = _mid(top); out = []; i = 0
    while i < n:
        s = i // hz; near = _mid(top[max(0, s - 3):s + 4]); lim = .28 * min(near, 2.5 * whole)
        if e[i] > lim and lim > 0:
            j = i
            while j < n and j < i + hz * 3 // 20 and e[j] > lim: j += 1
            c = max(range(i, j), key=lambda q: e[q])
            if out and c - out[-1] < hz // 4:
                if e[c] > e[out[-1]]: out[-1] = c
            else: out.append(c)
            i = j + 1
        else: i += 1
    r = hz * 3 // 50; hi = [max(x[max(0, c - r):c + r + 1]) for c in out]; lo = [min(x[max(0, c - r):c + r + 1]) for c in out]; up = _mid(hi) >= -_mid(lo) if out else True      # the spike points up or down
    return [max(range(max(0, c - r), min(n, c + r + 1)), key=lambda q: x[q] if up else -x[q]) for c in out], (x if up else [-v for v in x])

def measure(uv, hz=250):
    """30 numbers in the order of NAMES, or None when fewer than 5 beats are found"""
    n = len(uv)
    if hz != 250: raise ValueError("250 samples a second, as the band sends")
    if n < 5 * hz: return None
    b, x = beats(uv, hz)
    if len(b) < 5: return None
    rr = [(q - p) / hz for p, q in zip(b, b[1:])]; m = sum(rr) / len(rr); md = _mid(rr); d = [q - p for p, q in zip(rr, rr[1:])]
    cv = math.sqrt(sum((v - m) ** 2 for v in rr) / len(rr)) / m; run = best = 0
    for v in d: run = run + 1 if abs(v) < .06 * md else 0; best = max(best, run)
    turn = sum((q - p) * (s - q) < 0 for p, q, s in zip(rr, rr[1:], rr[2:])) / max(1, len(rr) - 2)
    L, R = 65, 100; cut = [x[c - L:c + R] for c in b if c - L >= 0 and c + R <= n]
    if len(cut) < 4: return None
    t = [_mid(col) for col in zip(*cut)]; q = [_corr(c[L - 15:L + 16], t[L - 15:L + 16]) for c in cut]; whole = [_corr(c, t) for c in cut]
    qrs = t[L - 15:L + 16]; size = max(qrs) - min(qrs) or 1.; pt = t[5:L - 15]; ends = [pt[0] + (pt[-1] - pt[0]) * i / (len(pt) - 1) for i in range(len(pt))]; bump = [u - v for u, v in zip(pt, ends)]; at = max(range(len(bump)), key=lambda i: bump[i])
    same = _mid([_corr(c[5:L - 15], pt) for c in cut]); half = .5 * max(qrs); width = sum(v > half for v in t[L - 25:L + 26]) / hz; tw = t[L + 25:]; heights = [max(c[L - 15:L + 16]) - min(c[L - 15:L + 16]) for c in cut]
    rest = [u - v for c in cut for u, v in zip(c, t)]; quiet = math.sqrt(sum(v * v for v in rest) / len(rest)) / size
    fast = _mid([abs(x[i + 1] - 2 * x[i] + x[i - 1]) for i in range(1, n - 1)]) / size; base = _mean(uv, hz // 2)
    f = _mean(x, 6); w = [f[i] - (f[i - 14] + f[i + 14]) / 2 for i in range(14, n - 14)]; far = [abs(w[i - 14]) for p, s in zip(b, b[1:]) for i in range(p + (s - p) // 2, max(p + (s - p) // 2 + 1, s - 45)) if 14 <= i < n - 14]
    out = [len(b), 60 / m, cv, math.sqrt(sum(v * v for v in d) / len(d)) / m, _mid([abs(v) for v in d]) / md, sum(abs(v) > .1 * md for v in d) / len(d), turn, sum(v < .82 * md for v in rr) / len(rr), sum(v > 1.18 * md for v in rr) / len(rr),
           _entropy([v / md for v in rr], .06), _entropy([v / md for v in d], .06), _corr(rr[:-1], rr[1:]), best / len(d), (_pct(rr, .9) - _pct(rr, .1)) / md, _mid(q), _pct(q, .1), bump[at] / size, same, at / hz, width,
           (max(tw) - min(tw)) / size, quiet, fast, math.log(size + 1), (_pct(heights, .9) - _pct(heights, .1)) / size, math.log((_pct(base, .95) - _pct(base, .05)) / size + .01),
           sum(uv[i] == uv[i - 1] for i in range(1, n)) / n, _mid(far) / size, max(rr + [b[0] / hz, (n - b[-1]) / hz]) / md, n / hz]
    return [round(float(v), 5) for v in out]
