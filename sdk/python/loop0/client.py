import asyncio
import struct
import time
import zlib
from contextlib import aclosing  # closed at once: left to Python, the "stop" of one reading goes out late and ends the next one
from collections import namedtuple
from . import protocol as p

Info = namedtuple("Info", p.STRUCTS["INFO"][1])
Vitals = namedtuple("Vitals", p.STRUCTS["VITALS"][1])
Hrv = namedtuple("Hrv", p.STRUCTS["HRV_EVENT"][1])
Spo2 = namedtuple("Spo2", "time percent ratio perfusion_pct")
LogRecord = namedtuple("LogRecord", p.STRUCTS["LOG_RECORD"][1])
RawInfo = namedtuple("RawInfo", p.STRUCTS["RAW_INFO"][1])
Motion = namedtuple("Motion", p.STRUCTS["MOTION_EVENT"][1])      # x, y, z in g, uptime_ms is the band's own clock
# red_ir: (unix_s, red, infrared), only during an SpO2 reading. ppg: (unix_s, counts); acc: (unix_s, x, y, z) in g; ecg: (unix_s, microvolts). uptime_ms is the band's clock at the start
RawPage = namedtuple("RawPage", "seq time uptime_ms ppg acc ecg red_ir")
_ECG = {v: k for k, v in vars(p.EcgState).items() if k.isupper()}
_SPO2 = {v: k for k, v in vars(p.Spo2State).items() if k.isupper()}
_STATUS = {v: k for k, v in vars(p.Status).items() if k.isupper()}


class BandError(Exception):
    """The band refused a request: `code` is the status name, such as REFUSED_CHARGING.
    Or the link failed: TIMEOUT, DISCONNECTED, or LINK_FAILED when the transport could not send (its own error is the __cause__)."""
    def __init__(self, code):
        super().__init__(code)
        self.code = code


class EcgBlock(tuple):
    """Samples in microvolts. `missing`: how many samples were lost on the way just before these. Never join the two sides, leave a gap of
    that length. The gap comes from the numbers of the band's events. Other live signals share these numbers, so with vitals() running at
    the same time a lost reading counts as a lost block too."""
    missing = 0


_ECG_BLOCK = 32
_GONE = object()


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
    out, i = {p.RawKind.PPG: [], p.RawKind.ACC: [], p.RawKind.ECG: [], p.RawKind.RED_IR: []}, 0
    while i < len(body):
        kind, count, dt = struct.unpack_from("<BBh", body, i)
        if kind not in out:
            raise ValueError("unknown signal")
        i += 4
        fmt, step = {p.RawKind.PPG: ("<I", 40), p.RawKind.ACC: ("<3h", 40), p.RawKind.ECG: ("<h", 4), p.RawKind.RED_IR: ("<2I", 40)}[kind]
        for k in range(count):
            v = struct.unpack_from(fmt, body, i)
            i += struct.calcsize(fmt)
            out[kind].append((zero + (dt + k * step) / 1000, *((q / 4096 for q in v) if kind == p.RawKind.ACC else v)))
    return RawPage(h["seq"], h["time"], h["uptime_ms"], out[p.RawKind.PPG], out[p.RawKind.ACC], out[p.RawKind.ECG], out[p.RawKind.RED_IR])


class Band:
    """async with Band(BleTransport()) as band: print(await band.info())"""

    def __init__(self, transport, timeout=5.0, idle=15.0):
        """timeout: longest wait for an answer. idle: longest silence in live readings and downloads. Both in seconds, both end in BandError TIMEOUT."""
        self._t, self._timeout, self._idle, self._seq = transport, timeout, idle, 0
        self._wait, self._subs, self.damaged, self._open, self._evt_seq = {}, [], 0, False, None
        self.missing = []      # log numbers that sync() could not get, although it asked again
        self._lock, self._newest = asyncio.Lock(), {}

    async def __aenter__(self):
        self._open, self._evt_seq = True, None
        try:
            await self._t.open(self._on_frame, self._lost)
        except BaseException:
            self._open = False
            raise
        return self

    async def __aexit__(self, *exc):
        self._end(None)
        await self._t.close()

    def _lost(self):
        self._end(_GONE)

    def _end(self, why):
        if not self._open:
            return
        self._open = False
        for f in self._wait.values():
            if not f.done():
                f.set_exception(BandError("DISCONNECTED"))
        for q in self._subs:
            q.put_nowait(why)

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
            lost = 0 if self._evt_seq is None else (seq - self._evt_seq - 1) & 0xFF
            self._evt_seq = seq
            for q in self._subs:
                q.put_nowait((kind, payload, lost))

    async def request(self, cmd, payload=b""):
        async with self._lock:
            if not self._open:
                raise BandError("DISCONNECTED")
            self._seq = (self._seq + 1) & 0xFF
            key = (cmd, self._seq)
            f = self._wait[key] = asyncio.get_running_loop().create_future()
            f.add_done_callback(lambda x: x.cancelled() or x.exception())      # it may fail before anyone waits for it
            try:
                await asyncio.wait_for(self._t.send(encode(cmd, self._seq, payload)), self._timeout)
                r = await asyncio.wait_for(f, self._timeout)
            except BandError:
                raise
            except asyncio.TimeoutError:
                raise BandError("TIMEOUT") from None
            except Exception as e:
                raise BandError("LINK_FAILED" if self._open else "DISCONNECTED") from e
            finally:
                self._wait.pop(key, None)
        if not r:
            raise BandError("BAD_FRAME")
        if r[0]:
            raise BandError(_STATUS.get(r[0], str(r[0])))
        return r[1:]

    async def info(self):
        """A band with older firmware sends a shorter INFO. What it does not have is 0; look at `protocol` first."""
        f = p.STRUCTS["INFO"][0]
        return Info(*struct.unpack(f, (await self.request(p.Cmd.GET_INFO)).ljust(struct.calcsize(f), b"\0")))

    async def set_time(self, unix=None, tz_minutes=None):
        """Without arguments: this computer's clock and its time zone, summer time included."""
        unix = int(time.time()) if unix is None else unix
        tz = time.localtime(unix).tm_gmtoff // 60 if tz_minutes is None else tz_minutes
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

    async def _events(self, start, stop, kinds, what=None):
        """(kind, payload, events lost just before it), until you close the band. Only `kinds` are handed over.
        Raises BandError DISCONNECTED when the link is lost, and TIMEOUT when none of `kinds` arrives for the idle time."""
        q, lost, loop = asyncio.Queue(), 0, asyncio.get_running_loop()
        self._subs.append(q)
        self._newest[what] = q
        try:
            await start()
            limit = loop.time() + self._idle
            while True:
                try:
                    e = await asyncio.wait_for(q.get(), max(0, limit - loop.time()))
                except asyncio.TimeoutError:
                    raise BandError("TIMEOUT") from None
                if e is None:
                    return
                if e is _GONE:
                    raise BandError("DISCONNECTED")
                lost += e[2]
                if e[0] in kinds:
                    limit = loop.time() + self._idle
                    yield e[0], e[1], lost
                    limit, lost = max(limit, loop.time() + self._idle), 0      # the time you spend on it does not count
        finally:
            self._subs.remove(q)
            try:
                if self._open and self._newest.get(what) is q:      # a loop left with `break` is closed late: it must not stop the reading after it
                    await stop()
            except BandError:
                pass

    def _stream(self, bit, *kinds):
        return self._events(lambda: self.request(p.Cmd.STREAM, bytes([bit])), lambda: self.request(p.Cmd.STREAM, b"\0"), kinds, "stream")

    async def vitals(self):
        """Live readings, about one a second. hr_x10 is 0 when no clear pulse is found. Like all live readings it ends with BandError when the link is lost."""
        async with aclosing(self._stream(p.Stream.VITALS, p.Evt.VITALS)) as events:
            async for _, d, _ in events:
                yield Vitals(*struct.unpack(p.STRUCTS["VITALS"][0], d))

    async def hrv(self):
        """Beat-to-beat variability, once a minute, worked out on the band with Ambiq's open code.
        rmssd_x10 is 0 when the minute was not good enough: moving, no clear pulse, or above 150 bpm."""
        async with aclosing(self._stream(p.Stream.VITALS, p.Evt.VITALS, p.Evt.HRV)) as events:
            async for k, d, _ in events:
                if k == p.Evt.HRV:
                    yield Hrv(*struct.unpack(p.STRUCTS["HRV_EVENT"][0], d))

    async def motion(self):
        """Acceleration in g, 25 a second. uptime_ms is the band's own clock."""
        async with aclosing(self._stream(p.Stream.MOTION, p.Evt.MOTION)) as events:
            async for _, d, _ in events:
                t, *g = struct.unpack(p.STRUCTS["MOTION_EVENT"][0], d)
                yield Motion(t, *(v / 4096 for v in g))

    async def ecg(self, seconds=30):
        """Blocks of 32 samples in microvolts, 250 per second. Not a medical recording.
        A block that follows lost ones says so in `block.missing`; `ecg_missing` is the total. A recording with a gap must not be joined together.
        Start with nothing touching the metal pad in the band's side, then rest a finger of the other hand on it within 10 s.
        `ecg_end` says why it ended, such as FINISHED or FINGER_LIFTED.
        Raises BandError: REFUSED_CHARGING, or FRAME_ON_SKIN if the frame already touches you."""
        self.ecg_end, self.ecg_missing, on = None, 0, False
        async with aclosing(self._events(lambda: self.request(p.Cmd.ECG_START, bytes([seconds])), lambda: self.request(p.Cmd.ECG_STOP), (p.Evt.ECG, p.Evt.ECG_STATE), "ecg")) as events:
            async for k, d, lost in events:
                n = (lost if on or not lost else lost - 1) * _ECG_BLOCK      # before the first block, one lost event is the note that the recording runs
                if k == p.Evt.ECG:
                    block, on = EcgBlock(struct.unpack("<%dh" % (len(d) // 2), d)), True
                    block.missing = n
                    self.ecg_missing += n
                    yield block
                elif d[0] == p.EcgState.RECORDING:
                    on = True
                else:
                    self.ecg_missing += n if on else 0
                    self.ecg_end = _ECG.get(d[0], str(d[0]))
                    return

    async def spo2(self, progress=None):
        """Blood oxygen: 35 s with the arm still. Returns Spo2, or None when the signal was not good enough; `spo2_end` says why.
        AN ESTIMATE, NOT CALIBRATED: per cent = 110 - 25 * ratio, a textbook line for finger clips. It can be wrong by many per cent.
        For research keep the ratio and the raw red and infrared light (raw_sync, red_ir). Never use it to decide about health.
        Raises BandError: REFUSED_CHARGING, BUSY during an ECG, NO_SENSOR."""
        self.spo2_end = None
        async with aclosing(self._events(lambda: self.request(p.Cmd.SPO2_START), lambda: self.request(p.Cmd.SPO2_STOP), (p.Evt.SPO2,), "spo2")) as events:
            async for _, d, _ in events:
                e = dict(zip(p.STRUCTS["SPO2_EVENT"][1], struct.unpack(p.STRUCTS["SPO2_EVENT"][0], d)))
                if e["state"] == p.Spo2State.MEASURING:
                    if progress:
                        progress(e["progress_pct"])
                    continue
                self.spo2_end = _SPO2.get(e["state"], str(e["state"]))
                return Spo2(e["time"], e["spo2_x10"] / 10, e["ratio_x1000"] / 1000, e["perfusion_x1000"] / 1000) if self.spo2_end == "DONE" else None

    async def log_range(self):
        return struct.unpack("<II", await self.request(p.Cmd.LOG_INFO))

    async def sync(self, since=0, progress=None):
        """Every stored record from `since` on. Keep last index + 1 and pass it next time. A `since` beyond the end means another band, or an
        erased log: it starts again from the first record. Records lost on the way are asked for again; `missing` has the numbers that never came."""
        self.missing = []
        first, end = await self.log_range()
        start = first if since > end else max(first, since)
        got, ask = {}, list(range(start, end))
        while ask:
            before, a, n = len(got), ask[0], ask[-1] + 1 - ask[0]
            try:
                async with aclosing(self._events(lambda: self.request(p.Cmd.LOG_READ, struct.pack("<II", a, n)), _nothing, (p.Evt.LOG_RECORD, p.Evt.LOG_END))) as events:
                    async for k, d, _ in events:
                        if k == p.Evt.LOG_END:
                            break
                        r = LogRecord(*struct.unpack(p.STRUCTS["LOG_RECORD"][0], d))
                        if start <= r.index < end:
                            got[r.index] = r
                            if progress:
                                progress(len(got), end - start)
                    else:
                        raise BandError("DISCONNECTED")
            except BandError as e:
                if e.code != "TIMEOUT" or len(got) == before:      # else only the end of the download was lost
                    raise
            ask = [i for i in ask if i not in got]
            if len(got) == before:
                self.missing = ask
                break
        return [got[i] for i in sorted(got)]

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
        async with aclosing(self._events(lambda: self.request(p.Cmd.RAW_READ, struct.pack("<II", start, 0xFFFFFFFF)), _nothing, (p.Evt.RAW_PART, p.Evt.RAW_END))) as events:
            async for k, d, _ in events:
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
