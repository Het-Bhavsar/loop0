"""Hum filter for the ECG, on made-up signals only. python3 test_ecg.py. With --write it renews ../ecg_hum.json, the example that the Dart filter must reproduce."""
import json, math, random, sys
from pathlib import Path
from loop0.ecg import remove_hum
FIX = Path(__file__).resolve().parent.parent / 'ecg_hum.json'; HZ = 250
def heart(n, bpm=62, drift=200, peak=1000):
    o = []
    for i in range(n):
        t = i / HZ; p = t % (60 / bpm); s = min(1, 60 / bpm / .6); g = lambda c, w, a: a * math.exp(-((p - c * s) / (w * (s if w > .02 else 1))) ** 2)
        o.append(peak * (g(.16, .022, .12) + g(.235, .008, -.1) + g(.25, .0095, 1.05) + g(.268, .009, -.2) + g(.47, .045, .28)) + drift * math.sin(2 * math.pi * .3 * t))
    return o
def hum(n, f, a, frm=0): return [a * (1 + .2 * math.sin(.6 * i / HZ)) * math.sin(2 * math.pi * f * i / HZ + 1) if i >= frm else 0. for i in range(n)]
rms = lambda v: math.sqrt(sum(x * x for x in v) / len(v))
def mix(h, u, noise=0., seed=1): r = random.Random(seed); return [round(a + b + r.gauss(0, noise)) if noise else round(a + b) for a, b in zip(h, u)]
N = 7500; bad = 0
def check(ok, text): global bad; bad += not ok; ok or print('FAILED', text)
if __name__ == '__main__':
    worst = 0
    for bpm in (45, 62, 110, 180):
        for f in (49.6, 50., 50.4, 60.):
            for a in (20, 130, 400):
                h = heart(N, bpm); c = remove_hum(mix(h, hum(N, f, a))); e = [x - y for x, y in zip(c.microvolts, h)]; left = rms(e) / (a / math.sqrt(2)); worst = max(worst, left)
                check(c.mains_hz == round(f / 10) * 10, f'{bpm} bpm, {f} Hz, {a} uV: found {c.mains_hz}'); check(left < .12, f'{bpm} bpm, {f} Hz, {a} uV: {left*100:.0f} % of the hum is left'); check(abs(c.hum_uv - a) < .15 * a, f'{bpm} bpm, {f} Hz: size {c.hum_uv:.0f}, wanted {a}')
                check(abs(max(c.microvolts) - max(h)) < 30 + .06 * a, f'{bpm} bpm, {f} Hz, {a} uV: the spike is {max(c.microvolts) - max(h):.0f} uV off')
        for noise in (0, 15, 60):
            x = mix(heart(N, bpm), [0.] * N, noise); c = remove_hum(x); check(c.mains_hz is None and c.microvolts == x, f'{bpm} bpm, noise {noise}, no hum: the recording must stay as it is, got {c.mains_hz} {c.hum_uv}')
    h = heart(N); c = remove_hum(mix(h, hum(N, 50, 130), 15)); check(rms([x - y for x, y in zip(c.microvolts, h)]) < 18, 'noise must not get in the way')
    c = remove_hum(mix(h, hum(N, 50, 200, 3750))); check(rms([x - y for x, y in zip(c.microvolts, h)][:3000]) < 6 and rms([x - y for x, y in zip(c.microvolts, h)][4500:]) < 16, 'hum that starts in the middle')
    for x in ([], [5], [0] * 499, [0] * N): c = remove_hum(x); check(c.microvolts == x and c.mains_hz is None, f'{len(x)} samples: leave alone')
    x = mix(heart(1500, 70), hum(1500, 49.8, 130), 8); c = remove_hum(x)
    gap = [600, 760]; y = [None if gap[0] <= i < gap[1] else v for i, v in enumerate(x)]; q = remove_hum(y)      # 5 blocks were lost on the way
    check([i for i, v in enumerate(q.microvolts) if v is None] == list(range(*gap)) and q.mains_hz == 50, 'a gap stays a gap'); check(max(abs(a - b) for a, b in zip(q.microvolts, c.microvolts) if a is not None) <= 25, 'next to a gap the hum goes as well')
    if '--write' in sys.argv: FIX.write_text(json.dumps(dict(gap=gap, gap_clean=q.microvolts, about='made-up signal, 6 s at 250 a second, microvolts. Written by sdk/python/test_ecg.py --write', hum=x, clean=c.microvolts, mains_hz=c.mains_hz, hum_uv=round(c.hum_uv, 3))))
    j = json.loads(FIX.read_text()); c = remove_hum(j['hum']); check(max(abs(a - b) for a, b in zip(c.microvolts, j['clean'])) <= 1, 'the shared example'); check(j['gap'] == gap and max(abs(a - b) for a, b in zip(q.microvolts, j['gap_clean']) if a is not None) <= 1, 'the shared example with a gap')
    print(f'ECG hum filter: at worst {worst*100:.0f} % of the hum is left, a clean recording is not changed' if not bad else f'{bad} failed'); sys.exit(bool(bad))
