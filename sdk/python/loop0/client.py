import asyncio
import struct
import time
import zlib
from collections import namedtuple
from . import protocol as p

Info = namedtuple("Info", p.STRUCTS["INFO"][1])
Vitals = namedtuple("Vitals", p.STRUCTS["VITALS"][1])
Hrv = namedtuple("Hrv", p.STRUCTS["HRV_EVENT"][1])
LogRecord = namedtuple("LogRecord", p.STRUCTS["LOG_RECORD"][1])
RawInfo = namedtuple("RawInfo", p.STRUCTS["RAW_INFO"][1])
# ppg: (unix_s, counts); acc: (unix_s, x, y, z) in g; ecg: (unix_s, microvolts). uptime_ms is the band's clock at the start
RawPage = namedtuple("RawPage", "seq time uptime_ms ppg acc ecg")
_ECG = {v: k for k, v in vars(p.EcgState).items() if k.isupper()}
_STATUS = {v: k for k, v in vars(p.Status).items() if k.isupper()}


class BandError(Exception):
    """The band refused a request. `code` is the status name, such as REFUSED_CHARGING."""
    def __init__(self, code):
        super().__init__(code)
        self.code = code


def crc16(data):
    c = 0xFFFF
    for b in data:
        c ^= b << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
    return c


def encode(kind, seq, payload=b""):
    if len(payload) > p.MAX_PAYLOAD:
        raise ValueError("payload too long")
    body = bytes([kind, seq, len(payload)]) + payload
    return body + struct.pack("<H", crc16(body))


def decode(frame):
    """Returns (kind, seq, payload). Raises ValueError on a damaged frame."""
    if len(frame) < 5 or frame[2] != len(frame) - 5 or crc16(frame[:-2]) != struct.unpack("<H", frame[-2:])[0]:
        raise ValueError("damaged frame")
    return frame[0], frame[1], bytes(frame[3:-2])


def decode_raw_page(page):
    """One 4 KB page of raw signals. Raises ValueError if it is damaged."""
    n = struct.calcsize(p.STRUCTS["RAW_PAGE"][0])
    if len(page) < n:
        raise ValueError("short page")
    h = dict(zip(p.STRUCTS["RAW_PAGE"][1], struct.unpack(p.STRUCTS["RAW_PAGE"][0], page[:n])))
    body = bytes(page[n:n + h["used"]])
    if h["magic"] != 0x31575253 or crc16(page[:n - 2]) != h["crc16"] or len(body) != h["used"] or zlib.crc32(body) != h["crc32"]:
        raise ValueError("damaged page")
    zero = h["time"] + h["uptime_ms"] % 1000 / 1000
    out, i = {p.RawKind.PPG: [], p.RawKind.ACC: [], p.RawKind.ECG: []}, 0
    while i < len(body):
        kind, count, dt = struct.unpack_from("<BBh", body, i)
        if kind not in out:
            raise ValueError("unknown signal")
        i += 4
        fmt, step = {p.RawKind.PPG: ("<I", 40), p.RawKind.ACC: ("<3h", 40), p.RawKind.ECG: ("<h", 4)}[kind]
        for k in range(count):
            v = struct.unpack_from(fmt, body, i)
            i += struct.calcsize(fmt)
            out[kind].append((zero + (dt + k * step) / 1000, *((q / 4096 for q in v) if kind == p.RawKind.ACC else v)))
    return RawPage(h["seq"], h["time"], h["uptime_ms"], out[p.RawKind.PPG], out[p.RawKind.ACC], out[p.RawKind.ECG])


class Band:
    """async with Band(BleTransport()) as band: print(await band.info())"""

    def __init__(self, transport, timeout=5.0):
        self._t, self._timeout, self._seq = transport, timeout, 0
        self._wait, self._subs, self.damaged = {}, [], 0
        self._lock = asyncio.Lock()

    async def __aenter__(self):
        await self._t.open(self._on_frame)
        return self

    async def __aexit__(self, *exc):
        for q in self._subs:
            q.put_nowait(None)
        await self._t.close()

    def _on_frame(self, raw):
        try:
            kind, seq, payload = decode(raw)
        except ValueError:
            self.damaged += 1
            return
        if kind & p.REPLY:
            f = self._wait.pop((kind & 0x7F, seq), None)
            if f and not f.done():
                f.set_result(payload)
        else:
            for q in self._subs:
                q.put_nowait((kind, payload))

    async def request(self, cmd, payload=b""):
        async with self._lock:
            self._seq = (self._seq + 1) & 0xFF
            key = (cmd, self._seq)
            f = self._wait[key] = asyncio.get_running_loop().create_future()
            try:
                await self._t.send(encode(cmd, self._seq, payload))
                r = await asyncio.wait_for(f, self._timeout)
            finally:
                self._wait.pop(key, None)
        if r[0]:
            raise BandError(_STATUS.get(r[0], str(r[0])))
        return r[1:]

    async def info(self):
        return Info(*struct.unpack(p.STRUCTS["INFO"][0], await self.request(p.Cmd.GET_INFO)))

    async def set_time(self, unix=None, tz_minutes=None):
        unix = int(time.time()) if unix is None else unix
        tz = -time.timezone // 60 if tz_minutes is None else tz_minutes
        await self.request(p.Cmd.SET_TIME, struct.pack("<Ih", unix, tz))

    async def haptic(self, effect=1):
        await self.request(p.Cmd.HAPTIC, bytes([effect]))

    async def light(self, levels, ms=1000):
        """Brightness 0 to 255 for the four lights, bottom one first. At most 5 seconds."""
        await self.request(p.Cmd.LIGHT, struct.pack("<4BH", *levels, ms))

    async def set_alarm(self, unix, effect=14):
        """Wake-up buzz at this clock time, at most 8 days ahead. None or 0 = no alarm; also stops one that rings.
        Set the time first. The band forgets the alarm if it resets, so send it again after connecting."""
        await self.request(p.Cmd.ALARM, struct.pack("<IB", int(unix or 0), effect))

    async def show_battery(self):
        await self.request(p.Cmd.SHOW_BATTERY)

    async def _events(self, start, stop, idle=None):
        """Events until the link closes, or until nothing arrives for `idle` seconds."""
        q = asyncio.Queue()
        self._subs.append(q)
        try:
            await start()
            while True:
                try:
                    e = await asyncio.wait_for(q.get(), idle)
                except asyncio.TimeoutError:
                    return
                if e is None:
                    return
                yield e
        finally:
            self._subs.remove(q)
            try:
                await stop()
            except (BandError, asyncio.TimeoutError, OSError, RuntimeError):
                pass

    async def vitals(self):
        """Live readings, about one a second. hr_x10 is 0 when no clear pulse is found."""
        async for k, d in self._events(lambda: self.request(p.Cmd.STREAM, bytes([p.Stream.VITALS])), lambda: self.request(p.Cmd.STREAM, b"\0")):
            if k == p.Evt.VITALS:
                yield Vitals(*struct.unpack(p.STRUCTS["VITALS"][0], d))

    async def hrv(self):
        """Beat-to-beat variability, once a minute, worked out on the band with Ambiq's open code.
        rmssd_x10 is 0 when the minute was not good enough: moving, no clear pulse, or above 150 bpm."""
        async for k, d in self._events(lambda: self.request(p.Cmd.STREAM, bytes([p.Stream.VITALS])), lambda: self.request(p.Cmd.STREAM, b"\0")):
            if k == p.Evt.HRV:
                yield Hrv(*struct.unpack(p.STRUCTS["HRV_EVENT"][0], d))

    async def ecg(self, seconds=30):
        """Blocks of 32 samples in microvolts, 250 per second. Not a medical recording.
        Start with nothing touching the metal frame, then rest a finger of the other hand on it within 10 s.
        `ecg_end` says why it ended, such as FINISHED or FINGER_LIFTED.
        Raises BandError: REFUSED_CHARGING, or FRAME_ON_SKIN if the frame already touches you."""
        self.ecg_end = None
        async for k, d in self._events(lambda: self.request(p.Cmd.ECG_START, bytes([seconds])), lambda: self.request(p.Cmd.ECG_STOP), idle=15.0):
            if k == p.Evt.ECG:
                yield struct.unpack("<%dh" % (len(d) // 2), d)
            elif k == p.Evt.ECG_STATE and d[0] != p.EcgState.RECORDING:
                self.ecg_end = _ECG.get(d[0], str(d[0]))
                return

    async def log_range(self):
        return struct.unpack("<II", await self.request(p.Cmd.LOG_INFO))

    async def sync(self, since=0, progress=None):
        """Every stored record from `since` on. Keep last index + 1 and pass it next time."""
        first, end = await self.log_range()
        out, start = [], max(first, since)
        async for k, d in self._events(lambda: self.request(p.Cmd.LOG_READ, struct.pack("<II", start, 0xFFFFFFFF)), _nothing):
            if k == p.Evt.LOG_RECORD:
                out.append(LogRecord(*struct.unpack(p.STRUCTS["LOG_RECORD"][0], d)))
                if progress:
                    progress(len(out), end - start)
            elif k == p.Evt.LOG_END:
                return out
        raise BandError("DISCONNECTED")

    async def erase_log(self):
        await self.request(p.Cmd.LOG_ERASE, struct.pack("<I", 0x45524153))


    async def raw_info(self):
        """Pages of raw signals on the band: first to next - 1. About 23 days fit."""
        return RawInfo(*struct.unpack(p.STRUCTS["RAW_INFO"][0], await self.request(p.Cmd.RAW_INFO)))

    async def raw_sync(self, since=0, progress=None):
        """Yields RawPage objects from page `since` on, as measured by the band. Keep last seq + 1 for the next time.
        A page that was damaged on the way or on the chip is left out; its number is missing."""
        i = await self.raw_info()
        start = i.first if since > i.next else max(i.first, since)
        got = {}
        async for k, d in self._events(lambda: self.request(p.Cmd.RAW_READ, struct.pack("<II", start, 0xFFFFFFFF)), _nothing, idle=15.0):
            if k == p.Evt.RAW_PART:
                seq, off = struct.unpack("<IH", d[:6])
                if off == 0:
                    got = {seq: b""}
                if len(got.get(seq, b"-" * 9999)) != off:
                    got = {}
                    continue
                got[seq] += d[6:]
                try:
                    page = decode_raw_page(got[seq])
                except ValueError:
                    continue
                got = {}
                if progress:
                    progress(seq + 1 - start, i.next - start)
                yield page
            elif k == p.Evt.RAW_END:
                return
        raise BandError("DISCONNECTED")

    async def raw_erase(self):
        await self.request(p.Cmd.RAW_ERASE, struct.pack("<I", 0x45524153))


async def _nothing():
    return None
