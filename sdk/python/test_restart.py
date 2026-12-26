"""Logs in which the band's clock does not simply go on, and links that lose frames or fall silent. python3 test_restart.py. With --write it renews ../restarts.json, which the JavaScript and Dart kits must reproduce."""
import asyncio, json, os, random, struct, subprocess, sys, time
from pathlib import Path
from types import SimpleNamespace as Rec
from loop0 import Band, BandError, SimTransport, stages as S
from loop0 import protocol as p
from loop0.client import encode
from loop0.scores import night
HERE = Path(__file__).resolve().parent; FIX = HERE.parent / 'restarts.json'; SIM = str(HERE.parent.parent / 'firmware/tests/band_sim'); T = 1766361600
def cases():
    g = random.Random(7); A = p.Flag.ASLEEP; hr = lambda s: round(10 * ((52 if s else 64) + g.gauss(0, 1.5)))
    def mins(t0, n, sleep, k0=0): return [[t0 + 60 * (k + k0), hr(sleep(k)), 40 + k % 9, 2 | (A if sleep(k) else 0)] for k in range(n)]
    for first in (4, 5, 6): yield f'asleep all day, restarted, nobody told the time, flag back after {first} minutes', mins(T, 900, lambda k: k >= 600) + mins(0, 180, lambda k: k >= first, 1)
    yield 'restarted in the night, clock set again an hour later', mins(T, 400, lambda k: k >= 100) + mins(0, 60, lambda k: k >= 5, 1) + mins(T + 60 * 470, 300, lambda k: k < 200)
    yield 'clock set back two hours in the night', mins(T, 400, lambda k: k >= 100) + mins(T + 60 * 280, 250, lambda k: k < 150)
    yield 'never told the time', mins(0, 500, lambda k: 60 <= k < 400)
    yield 'only short sleeps between restarts', mins(0, 50, lambda k: k > 5) + mins(0, 50, lambda k: k > 5) + mins(0, 50, lambda k: k > 5)
def check_logs():
    out = []
    for name, log in cases():
        rec = [Rec(time=t, hr_x10=h, rmssd_ms=v, flags=f) for t, h, v, f in log]; n = night(rec); st = S.stages(rec); out.append(dict(name=name, log=log, night=n, stages=st and st[1]))
        if n: assert 60 <= n['asleep_min'] <= n['in_bed_min'] <= 900 and n['end'] - n['start'] == 60 * n['in_bed_min'] and len(st[1]) == n['in_bed_min'], (name, n)
    assert [o['night'] and o['night']['asleep_min'] for o in out] == [305, 305, 305, 305, 305, 345, None], [o['night'] for o in out]
    if '--write' in sys.argv: FIX.write_text(json.dumps(dict(about='minute logs with a restart or a clock that jumps: time, bpm x 10, variability, flags; then what night() and stages() must give. Written by sdk/python/test_restart.py --write', cases=out)))
    assert json.loads(FIX.read_text())['cases'] == json.loads(json.dumps(out)), 'the shared examples'

class Fake:
    """a band in memory with `n` minutes. drop(kind, count) = true: that frame is lost"""
    def __init__(self, n=200, drop=lambda k, i: False): self.n, self.drop, self.seq, self.sent, self.asked, self.extra = n, drop, 250, {}, [], None
    async def open(self, on_frame, on_close=None): self.on, self.gone = on_frame, on_close
    async def close(self): pass
    def event(self, k, d):
        i = self.sent[k] = self.sent.get(k, 0) + 1; f = encode(k, self.seq & 255, d); self.seq += 1
        if not self.drop(k, i): self.on(f)
    async def send(self, f):
        cmd, seq, d = f[0], f[1], f[3:-2]; r = struct.pack('<II', 0, self.n) if cmd == p.Cmd.LOG_INFO else b''; self.on(encode(cmd | 128, seq, b'\0' + r)); loop = asyncio.get_running_loop()
        if cmd == p.Cmd.LOG_READ:
            a, k = struct.unpack('<II', d); self.asked.append((a, k)); z = min(self.n, a + k)
            for i in range(a, z): loop.call_soon(self.event, p.Evt.LOG_RECORD, struct.pack(p.STRUCTS['LOG_RECORD'][0], i, T + 60 * i, 600, 0, 3300, 0, 90, 2))
            loop.call_soon(self.event, p.Evt.LOG_END, struct.pack('<I', z))
        if cmd == p.Cmd.ECG_START:
            loop.call_soon(self.event, p.Evt.ECG_STATE, b'\1')
            for i in range(40): loop.call_soon(self.event, p.Evt.ECG, struct.pack('<32h', *range(32 * i, 32 * i + 32)))
            loop.call_soon(self.event, p.Evt.ECG_STATE, b'\2')
        if cmd == p.Cmd.STREAM and d[0] == p.Stream.MOTION: loop.call_soon(self.event, p.Evt.MOTION, struct.pack('<Ihhh', 1234, 4096, -2048, 0))
async def fails(what, code, within):
    t = time.monotonic()
    try: await asyncio.wait_for(what, within)
    except BandError as e: assert e.code == code, e.code; return time.monotonic() - t
    except asyncio.TimeoutError: raise SystemExit(f'hangs for ever, wanted {code}')
    raise SystemExit(f'ended without an error, wanted {code}')
async def first(gen):
    async for x in gen: return x
async def links():
    rec, state = p.Evt.LOG_RECORD, p.Evt.ECG_STATE
    async with Band(Fake(drop=lambda k, i: k == rec and i in (5, 6, 90))) as b:
        assert [r.index for r in await b.sync()] == list(range(200)) and b.missing == [] and b._t.asked == [(0, 200), (4, 86)], b._t.asked
        assert len(await b.sync(150)) == 50 and len(await b.sync(200)) == 0 and len(await b.sync(5000)) == 200
    async with Band(Fake(drop=lambda k, i: k == rec and i % 7 == 0), idle=.3) as b: assert len(await b.sync()) == 200
    class Hole(Fake):      # one record is damaged in the band's own memory
        def event(self, k, d):
            if k != rec or d[:4] != b'\x07\0\0\0': super().event(k, d)
    async with Band(Hole()) as b: assert len(await b.sync()) == 199 and b.missing == [7]
    async with Band(Fake(drop=lambda k, i: k == p.Evt.LOG_END and i == 1), idle=.3) as b: assert len(await b.sync()) == 200      # only the end was lost
    b = Band(Fake(drop=lambda k, i: k in (rec, p.Evt.LOG_END) and i > (3 if k == rec else 0)), idle=.3)
    async with b:      # silent in the middle, while live readings go on
        async def chatter():
            while True: b._t.event(p.Evt.VITALS, bytes(17)); await asyncio.sleep(.05)
        c = asyncio.create_task(chatter()); await fails(b.sync(), 'TIMEOUT', 5); c.cancel()
    for call in (lambda b: first(b.vitals()), lambda b: first(b.hrv()), lambda b: b.spo2()):
        async with Band(Fake(), idle=.3) as b: assert await fails(call(b), 'TIMEOUT', 5) < 2
        async with Band(Fake(), idle=30) as b: asyncio.get_running_loop().call_later(.1, b._t.gone); assert await fails(call(b), 'DISCONNECTED', 5) < 2
    b = Band(SimTransport(SIM, 1)); await b.__aenter__(); got = []; task = asyncio.create_task(b.sync(progress=lambda a, n: got.append(a)))
    while len(got) < 100: await asyncio.sleep(.005)
    b._t.proc.kill(); assert await fails(task, 'DISCONNECTED', 5) < 2; await fails(b.info(), 'DISCONNECTED', 5); await b.__aexit__()
    class Broken(Fake):
        async def send(self, f): raise ConnectionError('GATT write failed')
    async with Band(Broken()) as b: await fails(b.info(), 'LINK_FAILED', 5)
    # ECG: blocks 12 and 13 and the last one are lost. The numbers of the samples show where the gap belongs
    async with Band(Fake(drop=lambda k, i: k == p.Evt.ECG and i in (12, 13, 40))) as b:
        uv = []
        async for q in b.ecg(5): uv += [None] * q.missing + list(q)
        assert uv == [None if 352 <= i < 416 else i for i in range(39 * 32)] and b.ecg_missing == 96 and b.ecg_end == 'FINISHED'
    for lost, want in ((lambda k, i: k == state and i == 1, 0), (lambda k, i: k == p.Evt.ECG and i == 1, 32), (lambda k, i: False, 0)):      # the note at the start, or the first block
        async with Band(Fake(drop=lost)) as b:
            b._t.event(p.Evt.VITALS, bytes(17)); q = await first(b.ecg(5)); assert q.missing == want, (q.missing, want)
    async with Band(Fake()) as b: assert tuple(await first(b.motion())) == (1234, 1.0, -.5, 0.0)
    class Clock(Fake):
        async def send(self, f): self.time = f[3:-2]; await super().send(f)
    b = Band(Clock()); await b.__aenter__(); await b.set_time(T); await b.set_time(1782000000); print(struct.unpack('<Ih', b._t.time)[1], end=' ' if len(sys.argv) > 1 and sys.argv[1] == 'zone' else '\n')
if __name__ == '__main__':
    if sys.argv[1:] == ['zone']: asyncio.run(links()); sys.exit()
    check_logs()
    for zone, want in (('Europe/Berlin', 120), ('Asia/Kolkata', 330), ('America/New_York', -240)):      # 21 June: summer time counts
        got = subprocess.run([sys.executable, __file__, 'zone'], env={**os.environ, 'TZ': zone}, capture_output=True, text=True, cwd=HERE); assert got.returncode == 0 and got.stdout.split()[-1] == str(want), (zone, want, got.stdout, got.stderr[-600:])
    print('restarts and weak links: passed. Nights with a restart, records and ECG blocks lost on the way, a silent band, a dead link, set_time in summer')
