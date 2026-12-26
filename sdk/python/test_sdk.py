import asyncio, os, statistics
from loop0 import Band, BandError, SimTransport
from loop0.client import crc16, decode, encode
from loop0 import protocol as p
SIM = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../firmware/tests/band_sim")

def damaged():
    from loop0 import decode_raw_page
    import struct, zlib
    body = struct.pack("<BBh2I", 1, 2, 0, 7, 9); h = struct.pack("<IIIIIHHH", 0x31575253, 5, 1000, 2500, zlib.crc32(body), len(body), 0, 0)
    good = h + struct.pack("<H", crc16(h)) + body; q = decode_raw_page(good); assert q.seq == 5 and q.ppg == [(1000.5, 7), (1000.54, 9)], q
    for i in range(len(good)):
        try: decode_raw_page(good[:i] + bytes([good[i] ^ 1]) + good[i + 1:]); raise SystemExit(f"accepted a page with byte {i} damaged")
        except ValueError: pass

async def main():
    damaged()
    assert crc16(b"123456789") == 0x29B1
    for bad in (b"", b"\1\2\3", encode(1, 2, b"x")[:-1] + b"\0"):
        try: decode(bad); raise SystemExit("accepted a damaged frame")
        except ValueError: pass
    async with Band(SimTransport(SIM, speed=20)) as b:
        i = await b.info(); assert i.protocol == p.VERSION and i.flags & p.Flag.SIMULATED and i.log_count == 1440, i
        await b.set_time(1_800_000_000, 330); await b.haptic(14); await b.light([255, 80, 40, 0], 500); await b.show_battery()
        await b.set_alarm(1_800_000_000 + 3600); await b.set_alarm(None)
        try: await b.set_alarm(1_700_000_000); raise SystemExit("alarm in the past accepted")
        except BandError as e: assert e.code == "BAD_ARGUMENT"
        got = []
        async for v in b.vitals():
            got.append(v)
            if len(got) == 25: break
        hr = statistics.mean(v.hr_x10 for v in got[-10:]) / 10
        assert abs(hr - 62) < 4 and abs(got[-1].time - 1_800_000_000) < 120, (hr, got[-1])
        seen = []
        rec = await b.sync(progress=lambda n, t: seen.append(n)); assert len(rec) == 1440 and [r.index for r in rec] == list(range(1440)) and seen[-1] == 1440
        assert len(await b.sync(since=1400)) == 40
        from loop0.scores import night
        q = night(rec); assert q["asleep_min"] == 472 and q["in_bed_min"] == 479 and q["start"] == rec[120].time and 45 < q["hrv_ms"] < 75 and 48 < q["rest_bpm"] < 56, q
        assert night(rec[:120]) is None and night([]) is None and night(rec[100:170]) is None
        async for h in b.hrv():
            assert abs(h.hr_x10 / 10 - 62) < 2 and 25 < h.rmssd_x10 / 10 < 75 and h.good_pct > 80, h; break
        n = 0; peak = 0
        async for block in b.ecg(6): n += len(block); peak = max(peak, max(block))
        assert 6 * 250 - 96 <= n <= 6 * 250 and b.ecg_end == 'FINISHED' and 800 < peak < 1200, (n, peak)
        steps = []; ox = await b.spo2(steps.append); assert b.spo2_end == "DONE" and abs(ox.percent - 97) < 2 and abs(ox.ratio - .52) < .08 and .3 < ox.perfusion_pct < 2, ox
        assert steps == sorted(steps) and len(steps) > 25 and steps[-1] < 100, steps
        for call in (b.haptic(0), b.request(99)):
            try: await call; raise SystemExit("bad request accepted")
            except BandError as e: assert e.code in ("BAD_ARGUMENT", "UNKNOWN")
        # raw signals from the NAND flash: the ECG just made must be on the band as well, sample for sample evenly spaced
        r = await b.raw_info(); assert r.state == 2 and r.next > r.first and not r.lost, r
        pages = [x async for x in b.raw_sync()]; assert [x.seq for x in pages] == list(range(r.first, pages[-1].seq + 1)) and pages[-1].seq + 1 >= r.next
        uv = [s for x in pages for s in x.ecg]; light = [s for x in pages for s in x.ppg]; acc = [s for x in pages for s in x.acc]; tone = [s for x in pages for s in x.red_ir]
        assert 860 < len(tone) < 890 and all(140000 < s[1] < 155000 and 170000 < s[2] < 185000 for s in tone) and all(abs(q[0] - o[0] - .04) < .001 for o, q in zip(tone, tone[1:])), len(tone)
        assert n - 64 <= len(uv) <= n + 64 and 800 < max(s[1] for s in uv) < 1200, (len(uv), n)
        assert all(abs(q[0] - o[0] - .004) < .05 for o, q in zip(uv, uv[1:])) and all(abs(q[0] - o[0] - .04) < .001 for o, q in zip(light, light[1:]))
        assert 195000 < min(s[1] for s in light) and abs(statistics.mean(s[3] for s in acc) - 1) < .01 and abs(light[-1][0] - 1_800_000_000) < 200
        assert [x.seq async for x in b.raw_sync(since=10**9)][0] == r.first and [x.seq async for x in b.raw_sync(since=r.next - 1)][0] == r.next - 1
        await b.raw_erase(); r = await b.raw_info(); assert r.first == r.next and [x async for x in b.raw_sync()] == []
        await b.erase_log(); assert (await b.info()).log_count == 0 and b.damaged == 0
        print(f"python: live rate {hr:.1f} (simulated 62), variability {h.rmssd_x10 / 10:.0f} ms, night {q['asleep_min']} min asleep, 1440 records synced, blood oxygen {ox.percent:.1f} (simulated 97), ECG {n} samples, {len(pages)} raw pages with {len(uv)} ECG and {len(light)} light samples")
    async with Band(SimTransport(SIM, speed=20, charging=True)) as b:
        try:
            async for _ in b.ecg(5): raise SystemExit("ECG ran on the charger")
        except BandError as e: assert e.code == "REFUSED_CHARGING"; print("python: ECG on the charger is refused")
    async with Band(SimTransport(SIM, speed=20, charging=True)) as b:
        try: await b.spo2(); raise SystemExit("SpO2 ran on the charger")
        except BandError as e: assert e.code == "REFUSED_CHARGING"
    async with Band(SimTransport(SIM, speed=20, frame_on_skin=True)) as b:
        try:
            async for _ in b.ecg(5): raise SystemExit("ECG ran with the frame on the wrist")
        except BandError as e: assert e.code == "FRAME_ON_SKIN"; print("python: ECG with the frame on the wrist is refused")
asyncio.run(main()); print("python SDK: all passed")
