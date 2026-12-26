"""A band's life, from the first pairing to a night's sleep: the band's whole firmware (whole_band.c) on one side, the Python kit on the
other, a made-up wearer and radio in between. The app and the firmware update go the same way in app/phone/test/whole_band_test.dart.
    make whole && python3 journey.py [name ...]
Nothing here was measured on a person or over the air."""
import asyncio, math, os, re, struct, sys, tempfile, time, traceback
from pathlib import Path
from whole import HERE, Whole
sys.path.insert(0, str(HERE / '../../sdk/python'))
import loop0
from loop0 import protocol as P, stages as S
from loop0.scores import night as sleep_of
T0 = 1766700000  # a clock time to set
CASES = []
def case(f): CASES.append(f); return f
def near(a, b, by, what): assert abs(a - b) <= by, f'{what}: {a}, wanted {b} within {by}'
async def fails(code, coro):
    try: await coro
    except loop0.BandError as e: assert e.code == code or code == '*', f'{e.code}, wanted {code}'; return e
    except PermissionError as e: assert code == 'PAIR', e; return e
    raise AssertionError(f'worked, but should fail with {code}')
async def take(gen, seconds, band_seconds=None):
    out, t0 = [], None
    async for v in gen:
        out.append(v); t = getattr(v, 'time', None) or v.uptime_ms / 1000; t0 = t0 or t
        if t - t0 >= seconds: break
    await gen.aclose()
    return out
async def healthy(w, **want):
    s = await w.status()
    for k in 'afe_bad afe_late afe_frames nand_broke dropped'.split(): assert s[k] == 0, f'{k} = {s[k]}'
    assert s['dark_ma'] == 0, 'a light was on that should be dark'
    for k, v in want.items(): assert s[k] == v, f'{k} = {s[k]}, wanted {v}'
    return s
async def learned(w):
    """on the pack for a moment, as every new band is: it learns what 'nothing touches me' looks like. An ECG is refused before"""
    await w.world('wear', 0); await w.world('pack', 1); await w.world('skip', 15); await w.world('pack', 0); await w.world('wear', 1); await w.world('skip', 60)


@case
async def pairing(w):
    await w.world('skip', 3)
    stranger = loop0.Band(w.phone(who=7, pair=False))
    async with stranger as b: await fails('PAIR', b._t.send(loop0.client.encode(1, 1)))   # no health data, no command without pairing
    async with loop0.Band(w.phone(who=1)) as b:
        i = await b.info(); assert i.protocol == P.VERSION and i.time < T0, i
        await b.set_time(T0, 330); near((await b.info()).time, T0, 3, 'clock')
    try:
        async with loop0.Band(w.phone(who=2)): raise AssertionError('a second phone got in')
    except PermissionError: pass
    async with loop0.Band(w.phone(who=1)) as b: assert (await b.info()).time >= T0, 'the first phone still gets in'
    for _ in range(4): await w.world('tap', 2); await w.world('skip', 1.5)
    assert (await w.status())['bond'] == 1, 'four double taps on the arm forget nothing'
    await w.world('pack', 1); await w.world('skip', 12)
    for _ in range(4): await w.world('tap', 2); await w.world('skip', 1.5)
    assert (await w.status())['bond'] == -1, 'on the pack they free the band'
    await w.world('pack', 0); await w.world('skip', 2)
    async with loop0.Band(w.phone(who=2)) as b: await b.info()
    await healthy(w, bond=2)
    return 'one phone only, encrypted, freed by four double taps on the pack'

@case
async def pulse(w):
    await w.world('wear', 1); worst = 0
    async with loop0.Band(w.phone()) as b:
        await b.set_time(T0, 0)
        for bpm in (45, 62, 90, 135, 170):
            await w.world('heart', bpm, 15); await w.world('skip', 40); w.hr.clear()
            v = [x for x in await take(b.vitals(), 20) if x.hr_x10]; assert len(v) >= 18, f'{bpm}: {len(v)} readings in 20 s'
            e = max(abs(x.hr_x10 / 10 - bpm) for x in v); worst = max(worst, e); assert e < 4, f'{bpm}: off by {e:.1f}'
            assert w.hr and max(abs(h - bpm) for h in w.hr) < 5, 'the standard heart rate service, for gym machines'
        await w.world('wear', 0); await w.world('skip', 30); v = await take(b.vitals(), 5); assert all(x.hr_x10 == 0 for x in v[1:]), 'no old number once it is off the arm'
    await healthy(w)
    return f'45 to 170 bpm through the light chip, worst single reading off by {worst:.1f}'

@case
async def variability(w):
    await w.world('wear', 1); o = []
    async with loop0.Band(w.phone()) as b:
        await b.set_time(T0, 0)
        for j in (20, 40, 80):   # beat times wander by j ms: true RMSSD is j times the square root of 2
            await w.world('heart', 60, j); await w.world('skip', 90); h = [x.rmssd_x10 / 10 for x in await take(b.hrv(), 300) if x.rmssd_x10]
            m = sum(h) / len(h); o.append((round(j * 2 ** .5), round(m))); near(m, j * 2 ** .5, max(6, .2 * j * 2 ** .5), 'RMSSD')
    await healthy(w)
    return 'true and read, ms: ' + ', '.join(f'{a} and {b}' for a, b in o)

@case
async def moving(w):
    """arm noise: rather no number than a wrong one, and the steps count"""
    await w.world('wear', 1); await w.world('heart', 75, 15); await w.world('skip', 60)
    async with loop0.Band(w.phone()) as b:
        await b.set_time(T0, 0); await w.world('move', .3); await w.world('skip', 20)
        v = await take(b.vitals(), 30); assert all(x.flags & P.Flag.MOVING for x in v[2:]), 'moving'
        wrong = [x.hr_x10 / 10 for x in v if x.hr_x10 and abs(x.hr_x10 / 10 - 75) > 10]; assert len(wrong) <= len(v) * .1, f'{len(wrong)} of {len(v)} wrong: {wrong[:5]}'
        g = await take(b.motion(), 4); near(len(g), 100, 6, 'motion samples in 4 s'); near(sum(math.sqrt(x.x ** 2 + x.y ** 2 + x.z ** 2) for x in g) / len(g), 1, .15, 'gravity')
        await w.world('move', .003); await w.world('skip', 40); v = [x.hr_x10 / 10 for x in await take(b.vitals(), 10) if x.hr_x10]; near(sum(v) / len(v), 75, 3, 'back to rest')
    await healthy(w)
    return 'at most one reading in ten wrong while the arm shakes, right again at rest'

@case
async def raw_signals(w):
    """what a study needs: every sample of light and motion, from the memory chip, without a gap"""
    await w.world('wear', 1); await w.world('heart', 60, 10)
    async with loop0.Band(w.phone()) as b: await b.set_time(T0, 0)
    await w.world('skip', 1800)
    async with loop0.Band(w.phone()) as b:
        pages = [p async for p in b.raw_sync()]
    ppg = [s for p in pages for s in p.ppg]; acc = [s for p in pages for s in p.acc]; t = [x[0] for x in ppg]; d = [b - a for a, b in zip(t, t[1:])]
    assert len(pages) > 20 and [p.seq for p in pages] == list(range(pages[0].seq, pages[0].seq + len(pages))), 'every page, in order'
    assert len(ppg) > 25 * 1600 and max(d) < .5, f'{len(ppg)} samples of light, longest gap {max(d)}'
    near(len(ppg) / (t[-1] - t[0]), 25, .1, 'samples a second'); near(len(acc), len(ppg), 200, 'samples of motion')
    x = [v[1] for v in ppg[5000:5000 + 25 * 60]]; m = sum(x) / len(x); near(sum(1 for a, c in zip(x, x[1:]) if a >= m > c), 60, 14, 'dips of the light in a minute')
    await healthy(w)
    return f'{len(ppg)} samples of light and {len(acc)} of motion in 30 minutes, {len(pages)} pages, none missing'

@case
async def ecg(w):
    await w.world('wear', 1); await w.world('skip', 30)
    async with loop0.Band(w.phone()) as b:
        await b.set_time(T0, 0)
        first = (await fails('NO_SENSOR', b.ecg(10).__anext__())).code
    await learned(w); await w.world('heart', 70, 20)
    async with loop0.Band(w.phone()) as b:
        async for _ in b.ecg(10): pass
        assert b.ecg_end == 'NO_FINGER', b.ecg_end
        async def finger(at, on): await asyncio.sleep(at / w.speed); await w.world('finger', int(on))
        k = asyncio.create_task(finger(3, 1)); x = []
        async for s in b.ecg(30): x += s
        await k; assert b.ecg_end == 'FINISHED' and b.ecg_missing == 0 and abs(len(x) - 7500) <= 64, (b.ecg_end, b.ecg_missing, len(x))
        r = loop0.ecg.analyse(x) if hasattr(loop0, 'ecg') and hasattr(loop0.ecg, 'analyse') else None
        top = max(x); beats = [i for i in range(1, len(x) - 1) if x[i] > .6 * top and x[i] >= x[i - 1] and x[i] > x[i + 1]]; near(len(beats), 35, 3, 'heart beats in 30 s'); near(top, 900, 150, 'height in microvolts')
        await fails('FRAME_ON_SKIN', b.ecg(10).__anext__()); await w.world('finger', 0); await w.world('skip', 2)
        k = asyncio.gather(finger(3, 1), finger(9, 0)); n = 0
        async for s in b.ecg(30): n += len(s)
        await k; assert b.ecg_end == 'FINGER_LIFTED' and n < 2500, (b.ecg_end, n)
        await w.world('pack', 1); await w.world('skip', 5); await fails('REFUSED_CHARGING', b.ecg(10).__anext__()); await w.world('pack', 0); await w.world('skip', 5)
        pages = [p async for p in b.raw_sync()]; raw = [v for p in pages for v in p.ecg]; assert len(raw) >= 7400, 'the band keeps the recording too'
    await healthy(w)
    return f'30 s without a gap, {len(beats)} beats, {top} uV high; never on the charger. Before its first charge: {first}'

@case
async def blood_oxygen(w):
    await w.world('wear', 1); await w.world('heart', 65, 15); await w.world('skip', 60)
    async with loop0.Band(w.phone()) as b:
        await b.set_time(T0, 0); steps = []; r = await b.spo2(steps.append); assert r, b.spo2_end; near(r.ratio, .52, .04, 'ratio'); assert steps == sorted(steps) and steps[-1] > 80, steps
        async def shake(): await asyncio.sleep(15 / w.speed); await w.world('move', .3)
        k = asyncio.create_task(shake()); assert await b.spo2() is None and b.spo2_end == 'MOVED', b.spo2_end; await k
        await w.world('move', .003); await w.world('wear', 0); await w.world('skip', 5); assert await b.spo2() is None, 'nobody wears it'
    await healthy(w)
    return f'ratio {r.ratio:.3f} for a true 0.520, refused when moving or not worn. An estimate, not calibrated'

@case
async def taps_and_alarm(w):
    await w.world('wear', 1); await w.world('battery', 60); await w.world('skip', 12)   # the gauge is read every 10 s
    async with loop0.Band(w.phone()) as b: await b.set_time(T0, 0); await b.set_alarm(T0 + 600)
    await w.world('lamps'); await w.world('tap', 1); await w.world('skip', 1); assert set((await w.world('lamps')).split()) == {'0'}, 'one tap does nothing'
    await w.world('tap', 2); await w.world('skip', 1); l = [int(x) for x in (await w.world('lamps')).split()]; assert sum(v > 0 for v in l) in (2, 3), f'60 % on four lights: {l}'
    await w.world('skip', 8); await w.world('lamps'); s = await w.status(); assert s['lamps'] == s['motor'] == s['buzz'] == 0, 'both drivers sleep again'
    await w.world('skip', 600); s = await w.status(); assert s['buzz'] >= 1, 'the alarm rings without a phone'
    
    for _ in range(3): await w.world('tap', 2); await w.world('skip', 2)   # a tap during a buzz does not count: the motor shakes the sensor. A person taps again
    n = (await w.status())['buzz']; await w.world('skip', 60); assert (await w.status())['buzz'] == n, 'a double tap stops it'
    await healthy(w, motor=0)
    return 'one tap: nothing. Two: battery on the lights, or the alarm stops'

@case
async def one_night(w):
    """eight hours through light chip, motion chip, sleep code, log, radio and the kit's stages"""
    await w.world('wear', 1); await w.world('skip', 5)
    async with loop0.Band(w.phone()) as b: await b.set_time(T0, 0)
    await w.world('night'); s0 = await w.status(); await w.world('skip', 491 * 60); s1 = await w.status(); lit = (s1['lit'] - s0['lit']) / (491 * 60); assert lit > .97, f'the light rested {100 - 100 * lit:.0f} % of the night'
    async with loop0.Band(w.phone()) as b: log = await b.sync(); assert not b.missing
    r = [x for x in log if x.time >= T0]; assert len(r) >= 489 and max(b.time - a.time for a, b in zip(r, r[1:])) <= 61, 'every minute is in the log'
    n = sleep_of(r); start, st = S.stages(r); o = []
    for k in range(len(st)):
        m = round((start - T0 - 5) / 60) + k - 10; c = m % 90; o.append(S.AWAKE if m < 12 or 200 <= m < 209 or 330 <= m < 334 else S.DEEP if 20 < c < 60 and m < 200 else S.REM if c > 66 and m > 90 else S.LIGHT)
    same = sum(a == b for a, b in zip(o, st)) / len(st); assert 430 <= n['asleep_min'] <= 478, n; assert same > .65, f'{same:.2f}'
    await healthy(w, restarts=0)
    return f'{n["asleep_min"]} minutes asleep of 454 made, stages: {100 * same:.0f} % of the minutes as made, light on {100 * lit:.0f} % of the time'

@case
async def on_a_table(w):
    await w.world('skip', 60); a = await w.status(); await w.world('skip', 7200); b = await w.status(); share = (b['lit'] - a['lit']) / 7200; assert share < .15, share
    await w.world('wear', 1); await w.world('move', .1); await w.world('skip', 3); await w.world('move', .003); await w.world('skip', 25)
    async with loop0.Band(w.phone()) as c: await c.set_time(T0, 0); v = await take(c.vitals(), 5); assert v[-1].hr_x10, 'a pulse half a minute after it is put on'
    await healthy(w)
    return f'light on {100 * share:.0f} % of the time on a table, back with the first movement'

@case
async def weak_link(w):
    """three of ten meetings fail, then the phone walks away in the middle of a download"""
    await w.world('wear', 1); await w.world('skip', 3)
    async with loop0.Band(w.phone()) as b: await b.set_time(T0, 0)
    await w.world('skip', 3600); await w.world('weak', .3)
    async with loop0.Band(w.phone()) as b:
        log = await b.sync(); assert len(log) >= 59 and not b.missing, len(log); pages = [p.seq async for p in b.raw_sync()]; last = (await b.raw_info()).next; assert len(pages) >= .95 * (last - 1), (len(pages), last)
        async def away(): await asyncio.sleep(3 / w.speed); await w.world('weak', 1)
        k = asyncio.create_task(away()); got = []
        async def pull():
            async for p in b.raw_sync(): got.append(p.seq)
        e = await fails('DISCONNECTED', pull()); await k
    await w.world('weak', 0); await w.world('skip', 2)
    async with loop0.Band(w.phone()) as b: more = [p.seq async for p in b.raw_sync(got[-1] + 1 if got else 0)]; assert more and more == list(range(more[0], more[0] + len(more))), 'goes on where it stopped'
    await healthy(w, restarts=0)
    return 'log and raw data arrive whole over a bad link, and go on after a lost one'

@case
async def a_hang(w):
    """the main program stops for ever: the light goes out within a second, the band starts again and still knows its phone"""
    await w.world('wear', 1); await w.world('skip', 3)
    async with loop0.Band(w.phone()) as b: await b.set_time(T0, 0)
    await w.world('skip', 600); a = await w.status(); await w.world('hang', 100); await w.world('skip', 3); b = await w.status(); dark = b['uptime'] - a['uptime'] - (b['lit'] - a['lit']); assert dark > 1.5, f'the light stayed on: dark for {dark:.1f} s'
    w.put('t', b'skip 3'); await asyncio.sleep(1.0); assert w.restarts == ['processor watchdog'], w.restarts; w.waiting.clear()
    await w.world('skip', 5)
    async with loop0.Band(w.phone()) as c: log = await c.sync(); i = await c.info(); assert len(log) >= 9 and i.uptime_s < 60 and i.time < T0, (len(log), i)
    await healthy(w, dog=1, bond=1)
    return 'dark after a second, restarted after four, pairing and log kept, the phone sets the clock again'

@case
async def charging(w):
    await w.world('wear', 1); await w.world('battery', 40); await w.world('skip', 60); await w.world('pack', 1); await w.world('skip', 2.5); s = await w.status(); quiet = s['charge_ma']; assert quiet <= 10 and not s['lamps'], 'the pack looks for metal in its first 2 s'
    await w.world('skip', 60); s = await w.status(); assert s['charge_ma'] == 50 and s['lamps'] and s['battery'] < 42, s; assert s['led_ma'] == 0, 'no pulse light on the pack'
    await w.world('skip', 5400); s = await w.status(); assert 90 < s['battery'] <= 100, f'{s["battery"]:.0f} % after an hour and a half'
    await w.world('pack', 0); await w.world('skip', 60); s = await healthy(w); assert s['charge_ma'] == 0
    return f'{quiet:g} mA while the pack looks for metal, then 50 mA'


async def run(names):
    # the numbers in the stand-ins must be those of the real build
    conf = (HERE / '../app/prj.conf').read_text(); k = (HERE / '../app/Kconfig').read_text(); h = (HERE / 'whole/whole.h').read_text(); val = lambda n: int(re.search(rf'#define CONFIG_{n} (\d+)', h)[1])
    for n in ('BT_PERIPHERAL_PREF_LATENCY', 'BT_PERIPHERAL_PREF_TIMEOUT'): assert f'CONFIG_{n}={val(n)}\n' in conf + '\n', n
    for n in ('LOOP0_CHARGE_MA', 'LOOP0_CHARGE_MV'): assert re.search(rf'config {n}\n(?:\t.*\n)*?\tdefault {val(n)}\n', k), n
    todo = [c for c in CASES if not names or c.__name__ in names]; gate = asyncio.Semaphore(min(6, os.cpu_count() or 2)); bad = 0
    async def one(c):
        nonlocal bad
        async with gate:
            t = time.time()
            with tempfile.TemporaryDirectory() as d:
                try:
                    async with Whole(d, speed=60 if c is variability else 20, loud=len(todo) == 1) as w: r = await asyncio.wait_for(c(w), 240)
                    print(f'  ok    {c.__name__.replace("_", " "):16} {r}  ({time.time() - t:.0f} s)', flush=True)
                except Exception as e:
                    if len(todo) == 1: traceback.print_exc()
                    bad += 1; at = [f.lineno for f in traceback.extract_tb(e.__traceback__) if f.name == c.__name__]
                    print(f'  FAIL  {c.__name__.replace("_", " "):16} line {at[-1] if at else "?"}: {type(e).__name__} {e}', flush=True)
    await asyncio.gather(*map(one, todo)); print(f'whole band: {len(todo) - bad} of {len(todo)} passed'); return bad
if __name__ == '__main__': sys.exit(1 if asyncio.run(run(sys.argv[1:])) else 0)
