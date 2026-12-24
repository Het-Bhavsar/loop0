"""The inputs for Ambiq's sleep model, and the model itself when AMBIQ_SLEEP_MODEL names the file. Made-up motion: three days, nights 23:00 to 07:00."""
import os, random, math
from loop0.ambiq_sleep import epochs, features, predict
t0 = 1_800_000_000 // 86400 * 86400
acc = [(t0 + i / 25, 0.0, 0.0, 0.98) for i in range(125 * 13)]; e = epochs(acc); assert len(e) == 13 and all(v[1] == 0 and abs(v[2] - 90) < 1e-6 for v in e.values())
f = features(e); assert len(f) == 1 and abs(f[0][1][0] - 1) < 1e-4 and f[0][1][1:3] == [0, 0], f
e.pop(max(e) - 3); assert features(e)[0][1] is None or len(features(e)) == 1
assert features({}) == [] and epochs([]) == {} and epochs(acc, 720)[t0 // 5][0] == 43200
r = random.Random(3); ep, truth, a = {}, {}, 0
for k in range(3 * 17280):
    s = (k * 5) % 86400; asleep = s >= 82800 or s < 25200; truth[t0 + k * 5] = asleep
    if r.random() < (1 / 360 if asleep else .3): a = r.uniform(-80, 80)
    ep[t0 // 5 + k] = (s, abs(r.gauss(0, .002)) if asleep else abs(r.gauss(.03, .04)), a + r.gauss(0, .3 if asleep else 4))
rows = features(ep); assert len(rows) == (3 * 17280 - 12) // 6 + 1
m = os.environ.get('AMBIQ_SLEEP_MODEL')
if m:
    # Our inputs and answers were compared with Ambiq's own historical.py (sleepkit abf49ea) on these rows, 25 Dec 2026: the same.
    # Made-up motion cannot show how good the model is: on these nights it says "awake" throughout.
    p = predict(m, rows); assert len(p) == len(rows) and all(.26 < q < .74 for _, q in p), (min(q for _, q in p), max(q for _, q in p))
    print(f'Ambiq sleep model: runs. It agrees with the made-up nights on {sum((q > .5) == truth[t] for t, q in p) / len(p):.0%} of rows, which says nothing about real nights')
else: print('Ambiq sleep inputs: passed. The model itself was not run (set AMBIQ_SLEEP_MODEL to its file)')
