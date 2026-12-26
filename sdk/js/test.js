import { spawn } from 'node:child_process'; import { fileURLToPath } from 'node:url'; import assert from 'node:assert/strict';
import { Band, BandError, Cmd, Evt, Stream, crc16, decode, encode } from './loop0.js'; import { night, sleep } from './scores.js'; import { stages } from './stages.js'; import { removeHum } from './ecg.js'; import { readFileSync } from 'node:fs';
const SIM = fileURLToPath(new URL('../../firmware/tests/band_sim', import.meta.url));
class Sim { constructor(speed, charging, skin, more = [], env = {}) { this.a = [String(speed), charging ? '1' : '0', skin ? '1' : '0', ...more.map(String)]; this.env = { ...process.env, ...env }; }
  async open(on, off) { this.p = spawn(SIM, this.a, { env: this.env }); let b = Buffer.alloc(0); this.p.stdout.on('data', (d) => { b = Buffer.concat([b, d]); while (b.length >= 2 && b.length >= 2 + b.readUInt16LE(0)) { const n = b.readUInt16LE(0); on(new Uint8Array(b.subarray(2, 2 + n))); b = b.subarray(2 + n); } }); this.p.on('exit', off); }
  async send(f) { const h = Buffer.alloc(2); h.writeUInt16LE(f.length); this.p.stdin.write(Buffer.concat([h, f])); }
  close() { this.p.kill('SIGKILL'); } }
assert.equal(crc16(new TextEncoder().encode('123456789')), 0x29b1); assert.equal(decode(encode(1, 2).fill(0, 4)), null);
const b = await new Band(new Sim(20)).connect(); const i = await b.info(); assert.equal(i.log_count, 1440);
await b.setTime(); await b.haptic(14); await b.light([255, 80, 40, 0], 500); await b.showBattery(); await b.setAlarm(new Date(Date.now() + 3600e3)); await b.setAlarm(null); await assert.rejects(b.setAlarm(new Date(1e9)), (e) => e.code === 'BAD_ARGUMENT');
const v = []; await new Promise(async (ok) => { b.addEventListener('vitals', (e) => { v.push(e.detail); if (v.length === 25) ok(); }); await b.stream(Stream.VITALS); }); await b.stream(0);
const hr = v.slice(-10).reduce((s, x) => s + x.hr_x10, 0) / 100; assert.ok(Math.abs(hr - 62) < 4, String(hr));
const r = await b.sync(); assert.equal(r.length, 1440); assert.equal(r[1439].index, 1439); assert.equal((await b.sync(1400)).length, 40);
const q = night(r); assert.deepEqual([q.asleepMin, q.inBedMin, q.start], [472, 479, r[120].time]); assert.ok(q.hrvMs > 45 && q.hrvMs < 75 && q.restBpm > 48 && q.restBpm < 56, JSON.stringify(q)); assert.equal(night(r.slice(0, 120)), null);
await new Promise(async (ok) => { b.addEventListener('hrv', (e) => { assert.ok(Math.abs(e.detail.hr_x10 - 620) < 20 && e.detail.rmssd_x10 > 250 && e.detail.rmssd_x10 < 750, JSON.stringify(e.detail)); ok(); }, { once: true }); await b.stream(Stream.VITALS); }); await b.stream(0);
let n = 0; const st = []; await new Promise(async (ok) => { b.addEventListener('ecg', (e) => { n += e.detail.length; }); b.addEventListener('ecg_state', (e) => { st.push(e.detail); if (e.detail !== 'RECORDING') ok(); }); await b.startEcg(5); }); assert.deepEqual(st, ['RECORDING', 'FINISHED']); assert.ok(n > 1180 && n <= 1280, String(n));
const ox = await b.spo2(); assert.ok(ox.state === 'DONE' && Math.abs(ox.percent - 97) < 2 && Math.abs(ox.ratio - 0.52) < 0.08, JSON.stringify(ox));
const pg = [], ri = await b.rawInfo(); assert.equal(ri.state, 2); assert.equal(await b.rawSync(0, (x) => pg.push(x)), pg.length); assert.ok(pg.length >= ri.next - ri.first);
const uv = pg.flatMap((x) => x.ecg), lt = pg.flatMap((x) => x.ppg), tone = pg.flatMap((x) => x.red_ir); assert.ok(tone.length > 860 && tone.length < 890 && tone.every((x) => x[1] > 140000 && x[2] > 170000), String(tone.length)); assert.ok(Math.abs(uv.length - n) <= 64, `${uv.length} ${n}`); assert.ok(Math.max(...uv.map((x) => x[1])) > 800); assert.ok(lt.every((x, i) => !i || Math.abs(x[0] - lt[i - 1][0] - 0.04) < 0.001)); assert.equal(await b.rawSync(1e9), pg.length); await b.rawErase(); assert.equal(await b.rawSync(), 0);
await assert.rejects(b.haptic(0), (e) => e instanceof BandError && e.code === 'BAD_ARGUMENT'); assert.equal(b.damaged, 0); b.close();
const c = await new Band(new Sim(20, true)).connect(); await assert.rejects(c.startEcg(5), (e) => e.code === 'REFUSED_CHARGING'); await assert.rejects(c.spo2(), (e) => e.code === 'REFUSED_CHARGING'); c.close();
const w = await new Band(new Sim(20, false, true)).connect(); await assert.rejects(w.startEcg(5), (e) => e.code === 'FRAME_ON_SKIN'); w.close();
const ex = JSON.parse(readFileSync(new URL('../sleep_stages.json', import.meta.url))), made = ex.log.map(([time, hr_x10, flags]) => ({ time, hr_x10, flags, rmssd_ms: 0 })); // the same stages as the Python SDK
assert.deepEqual(stages(made), ex.stages); assert.equal(stages(made.slice(0, 30)), null); assert.equal(stages(made.map((x, i) => (i % 2 ? { ...x, hr_x10: 0 } : x))), null);
const nb = await new Band(new Sim(20, false, false, [ex.band_night.now, 2, 0], { LOOP0_NIGHT: '1' })).connect(), nr = (await nb.sync()).filter((x) => x.time >= ex.band_night.now - 86400); nb.close(); // a night through the band's own code
assert.equal(night(nr).start, ex.band_night.start); assert.deepEqual(stages(nr), ex.band_night.stages);
// logs with a restart or a clock that jumps: the same nights and stages as the Python SDK
for (const c of JSON.parse(readFileSync(new URL('../restarts.json', import.meta.url))).cases) {
  const log = c.log.map(([time, hr_x10, rmssd_ms, flags]) => ({ time, hr_x10, rmssd_ms, flags })), n = night(log), o = c.night;
  assert.deepEqual(n && [n.start, n.end, n.asleepMin, n.inBedMin, n.hrvMs, n.restBpm], o && [o.start, o.end, o.asleep_min, o.in_bed_min, o.hrv_ms, o.rest_bpm], c.name); assert.deepEqual(stages(log), c.stages, c.name);
}
assert.equal(sleep(255, 480, 255), 63);
const hx = JSON.parse(readFileSync(new URL('../ecg_hum.json', import.meta.url))), near = (a, b) => a.length === b.length && a.every((x, i) => (x === null || b[i] === null ? x === b[i] : Math.abs(x - b[i]) <= 1)); // the hum filter, as in Python
const hc = removeHum(hx.hum), hg = removeHum(hx.hum.map((x, i) => (i >= hx.gap[0] && i < hx.gap[1] ? null : x)));
assert.ok(near(hc.microvolts, hx.clean) && hc.mainsHz === hx.mains_hz && Math.abs(hc.humUv - hx.hum_uv) < 0.01); assert.ok(near(hg.microvolts, hx.gap_clean)); assert.deepEqual(removeHum(hx.clean).microvolts, hx.clean); assert.equal(removeHum(Array(499).fill(0)).mainsHz, null);
// a band in memory: drop(kind, count) = true loses that frame
class Fake { constructor(drop = () => false, n = 200) { this.drop = drop; this.n = n; this.seq = 250; this.sent = {}; this.asked = []; }
  async open(on, off) { this.on = on; this.off = off; } close() {}
  event(k, d) { const i = (this.sent[k] = (this.sent[k] ?? 0) + 1), f = encode(k, this.seq++ & 255, d); if (!this.drop(k, i, d)) this.on(f); }
  async send(f) {
    const c = f[0], v = new DataView(f.buffer, 3), w = (n, size, put) => { const b = new Uint8Array(size), q = new DataView(b.buffer); put(q); return b; };
    this.on(encode(c | 128, f[1], c === Cmd.LOG_INFO ? w(0, 9, (q) => q.setUint32(5, this.n, true)) : new Uint8Array(1)));
    if (c === Cmd.LOG_READ) { const a = v.getUint32(0, true), z = Math.min(this.n, a + v.getUint32(4, true)); this.asked.push([a, z]); setTimeout(() => { for (let i = a; i < z; i++) this.event(Evt.LOG_RECORD, w(0, 18, (q) => { q.setUint32(0, i, true); q.setUint32(4, 1766361600 + 60 * i, true); })); this.event(Evt.LOG_END, new Uint8Array(4)); }); }
    if (c === Cmd.ECG_START) setTimeout(() => { this.event(Evt.ECG_STATE, Uint8Array.of(1)); for (let i = 0; i < 40; i++) this.event(Evt.ECG, w(0, 64, (q) => { for (let k = 0; k < 32; k++) q.setInt16(2 * k, 32 * i + k, true); })); this.event(Evt.ECG_STATE, Uint8Array.of(2)); });
    if (c === Cmd.STREAM && f[3] === Stream.MOTION) this.event(Evt.MOTION, w(0, 10, (q) => { q.setUint32(0, 1234, true); q.setInt16(4, 4096, true); q.setInt16(6, -2048, true); }));
  } }
const fake = (drop, idle = 300, n = 200) => new Band(new Fake(drop, n), 1000, idle), code = (c) => (e) => e instanceof BandError && e.code === c;
const soon = (what) => { let t; return Promise.race([what, new Promise((_, no) => { t = setTimeout(() => no(new Error('hangs for ever')), 5000); })]).finally(() => clearTimeout(t)); };
let fb = await fake((k, i) => k === Evt.LOG_RECORD && [5, 6, 90].includes(i)).connect(); assert.deepEqual((await fb.sync()).map((x) => x.index), Array.from({ length: 200 }, (_, i) => i)); assert.deepEqual(fb.missing, []);
assert.equal((await fb.sync(150)).length, 50); assert.equal((await fb.sync(200)).length, 0); assert.equal((await fb.sync(5000)).length, 200);
fb = await fake((k, i, d) => k === Evt.LOG_RECORD && d[0] === 7).connect(); assert.equal((await fb.sync()).length, 199); assert.deepEqual(fb.missing, [7]);
fb = await fake((k, i) => k === Evt.LOG_END && i === 1).connect(); assert.equal((await soon(fb.sync())).length, 200); // only the end was lost
let ft = new Fake((k, i) => k === Evt.LOG_END || (k === Evt.LOG_RECORD && i > 3)); fb = await new Band(ft, 1000, 300).connect(); const chat = setInterval(() => ft.event(Evt.VITALS, new Uint8Array(17)), 50); await assert.rejects(soon(fb.sync()), code('TIMEOUT')); clearInterval(chat); // silent, while live readings go on
ft = new Fake(() => true); fb = await new Band(ft, 1000, 60000).connect(); setTimeout(() => ft.off(), 100); await assert.rejects(soon(fb.sync()), code('DISCONNECTED')); await assert.rejects(fb.info(), code('DISCONNECTED'));
ft = new Fake(); ft.send = async () => { throw new Error('GATT write failed'); }; fb = await new Band(ft).connect(); await assert.rejects(fb.info(), code('LINK_FAILED'));
fb = await fake((k, i) => k === Evt.ECG && [12, 13, 40].includes(i)).connect(); const fv = []; await soon(new Promise((ok) => { fb.addEventListener('ecg', ({ detail: d }) => fv.push(...Array(d.missing).fill(null), ...d)); fb.addEventListener('ecg_state', (e) => e.detail === 'FINISHED' && ok()); fb.startEcg(5); }));
assert.deepEqual(fv, Array.from({ length: 39 * 32 }, (_, i) => (i >= 352 && i < 416 ? null : i))); assert.equal(fb.ecgMissing, 96);
// a reading that ends and another that starts at once: nothing that is left of the first may end the second or take its result
const again = await new Band(new Sim(20)).connect(), seen = (ev) => soon(new Promise((ok) => again.addEventListener(ev, ok, { once: true })));
const one = again.spo2(); await new Promise((ok) => again.addEventListener('spo2', ok, { once: true })); again.stopSpo2(); const two = again.spo2();
assert.deepEqual(await soon(one), { state: 'STOPPED', percent: null, ratio: null, perfusionPct: null }); assert.equal((await soon(two)).state, 'DONE');
again.stream(Stream.VITALS); await seen('vitals'); again.stream(0); again.stream(Stream.VITALS); for (let i = 0; i < 3; i++) await seen('vitals'); again.stream(0);
again.startEcg(5); await seen('ecg'); again.stopEcg(); const ends = []; again.addEventListener('ecg_state', (e) => ends.push(e.detail)); await again.startEcg(5); await soon(new Promise((ok) => again.addEventListener('ecg_state', (e) => e.detail === 'RECORDING' || ok()))); assert.deepEqual(ends, ['RECORDING', 'FINISHED']); again.close();
await soon(new Promise((ok) => { fb.addEventListener('motion', ({ detail: d }) => { assert.deepEqual(d, { uptime_ms: 1234, x: 1, y: -0.5, z: 0 }); ok(); }); fb.stream(Stream.MOTION); }));
console.log(`js SDK: all passed. live rate ${hr.toFixed(1)} (simulated 62), 1440 records, blood oxygen ${ox.percent} (simulated 97), ECG ${n} samples, ${pg.length} raw pages, ECG refused on charger and with frame on skin, sleep stages, nights with a restart and hum filter as in Python, weak and dead links`);
