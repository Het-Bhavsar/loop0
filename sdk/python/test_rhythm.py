"""Research-only rhythm tool on made-up signals: python3 test_rhythm.py. How good it is on people: docs/sleep-and-rhythm.md."""
import json, math, random; from pathlib import Path; import loop0; from loop0 import rhythm as R; from loop0._beats import beats
def ecg(rr, p=True, noise=12, seed=1, hum=0, up=1):
    """30 s made of heartbeats: rr() gives the next gap in seconds"""
    g = random.Random(seed); at = [.5]
    while at[-1] < 31: at.append(at[-1] + rr(g))
    o = [0.] * 7500
    for a in at:
        for c, w, h in ((-.16, .022, 110 if p else 0), (-.022, .008, -90), (0, .0095, 1000), (.022, .009, -180), (.24, .045, 250)):
            for i in range(max(0, int((a + c - 4 * w) * 250)), min(7500, int((a + c + 4 * w) * 250) + 1)): o[i] += h * math.exp(-((i / 250 - a - c) / w) ** 2)
    ph = [g.uniform(0, 6) for _ in range(2)]
    if not p: o = [v + 45 * math.sin(2 * math.pi * 6.1 * i / 250 + ph[0]) for i, v in enumerate(o)]
    return [round(up * (v + 100 * math.sin(2 * math.pi * .25 * i / 250) + g.gauss(0, noise) + hum * math.sin(2 * math.pi * 50 * i / 250 + ph[1]))) for i, v in enumerate(o)], [a for a in at if a < 29.9]
if __name__ == '__main__':
    even, wild = (lambda g: .95 + g.gauss(0, .025)), (lambda g: g.uniform(.45, 1.15)); right = 0
    for s in range(12):
        for up in (1, -1):
            for hum in (0, 150):
                a, b = R.sort_rhythm(ecg(even, seed=s, hum=hum, up=up)[0]), R.sort_rhythm(ecg(wild, p=False, seed=s, hum=hum, up=up)[0]); assert a.label != 'possible_af' and b.label != 'regular', (s, up, hum, a, b); right += (a.label == 'regular') + (b.label == 'possible_af'); assert (a.mains_hz == 50) == (hum > 0)
    for rr in (even, wild, lambda g: .42 + g.gauss(0, .01), lambda g: 1.4 + g.gauss(0, .04)):
        x, at = ecg(rr, seed=3); found, _ = beats(x); assert len(found) == len([a for a in at if a * 250 < 7500]) and max(abs(f / 250 - a) for f, a in zip(found, at)) < .02, (len(found), len(at))
    g = random.Random(2); n = R.sort_rhythm([round(g.gauss(0, 400)) for _ in range(7500)]); assert n.label == 'noisy', n
    assert R.sort_rhythm([0] * 7500).label == 'noisy'
    try: R.sort_rhythm([0] * 1000); assert False
    except ValueError: pass
    assert abs(sum(n.shares.values()) - 1) < 1e-9 and 'not a diagnosis' in n.warning and not hasattr(loop0, 'sort_rhythm'), 'research only: import it on purpose'
    app = Path(__file__).resolve().parents[2] / 'app/phone/lib'; assert not any('possible_af' in p.read_text() or 'sort_rhythm' in p.read_text() for p in app.rglob('*.dart')), 'the app must not judge rhythm'
    print(f'rhythm tool, made-up signals: {right} of 96 with the expected label, no even rhythm called possible AFib')
