import { spawn } from 'node:child_process'; import { fileURLToPath } from 'node:url'; import assert from 'node:assert/strict';
import { Band, BandError, Stream, crc16, decode, encode } from './loop0.js'; import { night } from './scores.js';
const SIM = fileURLToPath(new URL('../../firmware/tests/band_sim', import.meta.url));
class Sim { constructor(speed, charging, skin) { this.a = [String(speed), charging ? '1' : '0', skin ? '1' : '0']; }
  async open(on, off) { this.p = spawn(SIM, this.a); let b = Buffer.alloc(0); this.p.stdout.on('data', (d) => { b = Buffer.concat([b, d]); while (b.length >= 2 && b.length >= 2 + b.readUInt16LE(0)) { const n = b.readUInt16LE(0); on(new Uint8Array(b.subarray(2, 2 + n))); b = b.subarray(2 + n); } }); this.p.on('exit', off); }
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
const pg = [], ri = await b.rawInfo(); assert.equal(ri.state, 2); assert.equal(await b.rawSync(0, (x) => pg.push(x)), pg.length); assert.ok(pg.length >= ri.next - ri.first);
const uv = pg.flatMap((x) => x.ecg), lt = pg.flatMap((x) => x.ppg); assert.ok(Math.abs(uv.length - n) <= 64, `${uv.length} ${n}`); assert.ok(Math.max(...uv.map((x) => x[1])) > 800); assert.ok(lt.every((x, i) => !i || Math.abs(x[0] - lt[i - 1][0] - 0.04) < 0.001)); assert.equal(await b.rawSync(1e9), pg.length); await b.rawErase(); assert.equal(await b.rawSync(), 0);
await assert.rejects(b.haptic(0), (e) => e instanceof BandError && e.code === 'BAD_ARGUMENT'); assert.equal(b.damaged, 0); b.close();
const c = await new Band(new Sim(20, true)).connect(); await assert.rejects(c.startEcg(5), (e) => e.code === 'REFUSED_CHARGING'); c.close();
const w = await new Band(new Sim(20, false, true)).connect(); await assert.rejects(w.startEcg(5), (e) => e.code === 'FRAME_ON_SKIN'); w.close();
console.log(`js SDK: all passed. live rate ${hr.toFixed(1)} (simulated 62), 1440 records, ECG ${n} samples, ${pg.length} raw pages, ECG refused on charger and with frame on skin`);
