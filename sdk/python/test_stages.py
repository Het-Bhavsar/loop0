"""Sleep stages on a made-up night: python3 test_stages.py. With --write it renews ../sleep_stages.json, the example that the Dart code must reproduce. How good the estimate is on people: docs/sleep-and-rhythm.md."""
import asyncio, json, math, os, random, sys; from pathlib import Path; from types import SimpleNamespace as Rec; from loop0 import Band, SimTransport, stages as S; from loop0.scores import night
FIX = Path(__file__).resolve().parent.parent / 'sleep_stages.json'; T0 = 1766600000
def made_up():
    """awake, then cycles of 90 minutes: deep early (slow and even pulse), REM late (faster and uneven), two times up, a gap of 7 minutes, some minutes without a pulse"""
    g = random.Random(4); o = []
    for m in range(470):
        up = m < 12 or 200 <= m < 209 or 330 <= m < 334; c = m % 90; deep = 20 < c < 60 and m < 200; rem = c > 66 and m > 90
        if 400 <= m < 407: continue
        hr = (66 if up else 50 if deep else 60 if rem else 55) + g.gauss(0, .4 if deep else 2.6 if rem else 1.2); o.append((T0 + 60 * m + g.randint(-2, 2) * (m > 0), 0 if m % 41 == 7 else round(10 * hr), (4 if up or g.random() < (.0 if deep else .04) else 0) | (0 if up or m < 17 or 209 <= m < 214 or 334 <= m < 339 else 64)))
    return o
async def from_band(now=T0 // 86400 * 86400 + 66600):
    """the simulated band measures a made-up night: motion and pulse through its own code, the log, the protocol, this kit. Times from 18:30 UTC back"""
    sim = SimTransport(str(FIX.parent.parent / 'firmware/tests/band_sim'), speed=20); sim.args += [str(now), '2', '0']; os.environ['LOOP0_NIGHT'] = '1'
    async with Band(sim) as b: rec = [r for r in await b.sync() if r.time >= now - 86400]
    del os.environ['LOOP0_NIGHT']; bed = now // 86400 * 86400 - 3600; mv = {round((r.time - bed) / 60) for r in rec if r.flags & 4}; assert len(mv & {*range(12), *range(200, 209), *range(330, 334)}) >= 23 and len(mv & set(range(480))) < 40, sorted(mv); start, st = S.stages(rec); n = night(rec); o = []      # in bed at 23:00
    for k in range(len(st)): m = round((start - bed) / 60) + k; c = m % 90; o.append(S.AWAKE if m < 12 or 200 <= m < 209 or 330 <= m < 334 else S.DEEP if 20 < c < 60 and m < 200 else S.REM if c > 66 and m > 90 else S.LIGHT)
    same = sum(a == b for a, b in zip(o, st)) / len(st); assert 12 <= (start - bed) / 60 <= 25 and 440 <= n['asleep_min'] <= 475, n; assert same > .7, same; assert st[180:200].count(S.AWAKE) >= 5, 'the time up is found'
    return dict(now=now, start=start, stages=st), same
if __name__ == '__main__':
    log = made_up(); rec = [Rec(time=t, hr_x10=h, rmssd_ms=0, flags=f) for t, h, f in log]; start, st = S.stages(rec); n = night(rec); c = [st.count(k) for k in range(4)]
    assert start == n['start'] and len(st) == n['in_bed_min'], 'one stage for every minute in bed'
    assert abs(sum(c[1:]) - n['asleep_min']) <= 1, 'the stages add up to the time asleep'
    late, early = st[len(st) // 2:], st[:len(st) // 2]; assert early.count(S.DEEP) > late.count(S.DEEP) and late.count(S.REM) > early.count(S.REM) and min(c) > 0, c
    assert S.stages(rec[:30]) is None and S.stages([]) is None, 'no night'
    assert S.stages([Rec(time=r.time, hr_x10=0 if i % 2 else r.hr_x10, rmssd_ms=0, flags=r.flags) for i, r in enumerate(rec)]) is None, 'half of the pulse is missing'
    band, same = asyncio.run(from_band())
    if '--write' in sys.argv: FIX.write_text(json.dumps(dict(about='made-up night: time, bpm x 10, flags; then the stage of every minute. band_night: the night that band_sim measures with LOOP0_NIGHT=1. Written by sdk/python/test_stages.py --write', log=log, stages=st, band_night=band)))
    j = json.loads(FIX.read_text()); assert [list(x) for x in log] == j['log'] and st == j['stages'] and band == j['band_night'], 'the shared example'
    print('sleep stages, made-up night:', dict(zip(S.NAMES, c)), f'minutes. A night through the band code: {100 * same:.0f} % of the minutes as made')
