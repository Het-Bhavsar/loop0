"""Talks to whole_band: a phone's radio on one side, the made-up world on the other. See whole_band.c for the messages."""
import asyncio, os
from pathlib import Path
HERE = Path(__file__).resolve().parent


class Whole:
    """One band. `phone()` gives a transport for loop0.Band; `world()` changes what happens around the band."""
    def __init__(self, folder, speed=20, loud=False):
        self.folder, self.speed, self.loud, self.q, self.waiting = folder, speed, loud, {}, {}
        self.on_frame = self.on_close = self.on_update = lambda *_: None
        self.hr, self.battery, self.restarts, self.gone = [], [], [], 0

    async def __aenter__(self):
        Path(self.folder).mkdir(exist_ok=True)
        env = {**os.environ, **({'LOOP0_LOUD': '1'} if self.loud else {})}
        self.p = await asyncio.create_subprocess_exec(str(HERE / 'whole_band'), str(self.folder), str(self.speed), stdin=asyncio.subprocess.PIPE, stdout=asyncio.subprocess.PIPE, env=env)
        self.task = asyncio.create_task(self._pump())
        return self

    async def __aexit__(self, *e):
        self.p.stdin.close()
        code = await asyncio.wait_for(self.p.wait(), 20)
        self.task.cancel()
        if code and not (e and e[0]): raise RuntimeError(f'the band stopped with error {code}, see above')

    async def _pump(self):
        try:
            while True:
                n = int.from_bytes(await self.p.stdout.readexactly(2), 'little')
                m = await self.p.stdout.readexactly(n)
                k, b = chr(m[0]), m[1:]
                if k == 'N': self.on_frame(b)
                elif k == 'H': self.hr.append(b[1])
                elif k == 'B': self.battery.append(b[0])
                elif k == 'U': self.on_update(b)
                elif k == 'D':
                    self.gone += 1
                    for x in 'WP': # whoever waits for an answer hears that the link is gone
                        for f in self.waiting.pop(x, []): f.done() or f.set_result(b'\xff' if x == 'W' else b'\0')
                    self.on_close()
                elif k == 'R':
                    self.restarts.append(b.decode())
                    self.on_close()
                elif self.waiting.get(k): self.waiting[k].pop(0).set_result(b)
        except asyncio.IncompleteReadError:
            for w in self.waiting.values():
                for f in w: f.done() or f.set_exception(RuntimeError('the band stopped'))
            self.on_close()

    def put(self, kind, b=b''):
        self.p.stdin.write((len(b) + 1).to_bytes(2, 'little') + kind.encode() + b)

    async def ask(self, kind, b, reply, timeout=600):
        f = asyncio.get_running_loop().create_future()
        self.waiting.setdefault(reply, []).append(f)
        self.put(kind, b)
        return await asyncio.wait_for(f, timeout)

    async def world(self, *a):
        r = (await self.ask('t', ' '.join(map(str, a)).encode(), 'T')).decode()
        if r.startswith('unknown'): raise ValueError(r)
        return r

    async def status(self):
        return {k: float(v) for k, v in (x.split('=') for x in (await self.world('status')).split())}

    def phone(self, who=1, pair=True): return Phone(self, who, pair)


class Phone:
    """Bluetooth, as a phone does it: connect, pair, listen. A transport for loop0.Band"""
    def __init__(self, band, who, pair): self.band, self.who, self.pair = band, who, pair

    async def open(self, on_frame, on_close=lambda: None):
        b = self.band
        for _ in range(200): # a phone looks until it finds the band
            if (await b.ask('c', bytes([self.who]), 'C'))[0]: break
            await asyncio.sleep(0.05)
        else: raise RuntimeError('no band found')
        b.on_frame, b.on_close = on_frame, on_close
        if self.pair and not (await b.ask('p', bytes([self.who]), 'P'))[0]:
            b.put('d')
            raise PermissionError('the band is paired with another phone')
        b.put('n', b'\1')

    async def send(self, frame):
        e = (await self.band.ask('w', frame, 'W'))[0]
        if e: raise PermissionError(f'write refused, error {e}')

    async def close(self):
        self.band.on_close = lambda *_: None
        self.band.put('d')
