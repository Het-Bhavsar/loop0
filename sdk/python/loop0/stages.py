"""Estimates sleep stages from the minute log. A rough estimate: on 28 people it had never seen, 63 of 100 minutes matched a sleep lab, and calling every minute light would match 57.
Learned from Apple Watch recordings, never tried on a LOOPØ band. Same rules as stages() in the Dart SDK. How it was trained and how good it is: docs/sleep-and-rhythm.md."""
import math
from .scores import kept, night, stretches
NAMES = ("awake", "light", "deep", "rem"); AWAKE, LIGHT, DEEP, REM = range(4)

class _NONE: hr_x10 = 0; flags = 0

def _win(x, w, f): n = len(x); return [f([x[min(n - 1, max(0, j))] for j in range(i - w, i + w + 1)]) for i in range(n)]
def _mean(v): return sum(v) / len(v)
def _sd(v): m = _mean(v); return math.sqrt(sum((a - m) ** 2 for a in v) / len(v))
def _pct(s, p): q = p * (len(s) - 1); a = int(q); return s[a] + (q - a) * (s[min(a + 1, len(s) - 1)] - s[a])

def features(rec, keep, moving=4):
    """19 numbers a minute, for minutes without gaps. None when the pulse is missing in more than 4 of 10"""
    n = len(rec); have = [i for i in range(n) if rec[i].hr_x10]
    if len(have) < .6 * n: return None
    hr, k = [0.] * n, 0
    for i in range(n):      # a missing pulse: a straight line between the neighbours
        while k + 1 < len(have) and have[k + 1] <= i: k += 1
        a = have[k]; b = have[min(k + 1, len(have) - 1)]; hr[i] = (rec[a].hr_x10 if i <= a or a == b else rec[a].hr_x10 + (rec[b].hr_x10 - rec[a].hr_x10) * (i - a) / (b - a)) / 10
    s = sorted(hr); mid = _pct(s, .5); sp = max(2., _pct(s, .75) - _pct(s, .25)); z = [min(4., max(-4., (v - mid) / sp)) for v in hr]; step = [abs(hr[i] - hr[max(0, i - 1)]) for i in range(n)]
    mv = [float(r.flags & moving != 0) for r in rec]; up = [0. if q else 1. for q in keep]; t = [i / 60 for i in range(n)]; log = lambda v, c: [math.log(a + c) for a in v]
    return [list(r) for r in zip(z, _win(z, 2, _mean), _win(z, 7, _mean), _win(z, 20, _mean), log(_win(hr, 2, _sd), .3), log(_win(hr, 5, _sd), .3), log(_win(hr, 12, _sd), .3), log(_win(step, 4, _mean), .2),
        mv, _win(mv, 1, max), _win(mv, 3, _mean), _win(mv, 10, _mean), _win(mv, 20, _mean), [min(a, 8) / 4 for a in t], [math.exp(-3 * a) for a in t], [math.sin(2 * math.pi * a / 1.5) for a in t], [math.cos(2 * math.pi * a / 1.5) for a in t], up, _win(up, 3, _mean))]

def decode(F, awake, M):
    """the stage of every minute, looking at the whole night at once. Minutes that night() counts as awake stay awake, the others get a sleep stage"""
    T, n = M['T'], len(F); P = []
    for f in F: v = [b + sum(a * x for a, x in zip(w, f)) for w, b in zip(M['W'], M['B'])]; top = max(v); P.append([math.exp(.5 * (a - top)) for a in v])
    norm = lambda v: [a / sum(v) for a in v]; A = [norm([a * b for a, b in zip((.45, .53, .01, .01), P[0])])]; B = [[1.] * 4]
    for p in P[1:]: A.append(norm([p[j] * sum(A[-1][i] * T[i][j] for i in range(4)) for j in range(4)]))
    for p in P[:0:-1]: B.append(norm([sum(T[i][j] * p[j] * B[-1][j] for j in range(4)) for i in range(4)]))
    B.reverse(); return [AWAKE if w else max((LIGHT, DEEP, REM), key=lambda s: a[s] * b[s]) for a, b, w in zip(A, B, awake)]

def stages(records):
    """(start in unix seconds, one stage a minute) for the night that night() finds, or None without a night or with too little pulse"""
    from . import _sleep_model as m
    records = list(records); n = night(records)
    if n is None: return None
    part = next(p for p in stretches(records) if {n['start'], n['end'] - 60} <= {r.time for r in p})      # after a restart the same times may come twice
    rec = [r for r in part if n['start'] <= r.time < n['end']]; k = kept(rec); grid = [_NONE] * n['in_bed_min']; keep = [False] * len(grid)
    for i, r in enumerate(rec):      # one place a minute; minutes the band missed stay empty and count as awake
        j = min(len(grid) - 1, int((r.time - n['start']) / 60 + .5)); grid[j] = r; keep[j] = keep[j] or i in k
    F = features(grid, keep)
    return None if F is None else (n['start'], decode(F, [not a for a in keep], dict(W=m.W, B=m.B, T=m.T)))
