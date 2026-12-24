// LOOPØ band SDK for the browser (Web Bluetooth) and Node. No dependencies.
import { Cmd, EcgState, Evt, Flag, MAX_PAYLOAD, REPLY, RawKind, STRUCTS, Status, Stream, UUID } from './protocol.js';
export { Cmd, EcgState, Evt, Flag, RawKind, Status, Stream, UUID };
const SIZE = { u8: 1, u16: 2, i16: 2, u32: 4 };
const NAME = Object.fromEntries(Object.entries(Status).map(([k, v]) => [v, k]));

export function crc16(d) {
  let c = 0xffff;
  for (const b of d) { c ^= b << 8; for (let i = 0; i < 8; i++) c = c & 0x8000 ? ((c << 1) ^ 0x1021) & 0xffff : (c << 1) & 0xffff; }
  return c;
}
export function encode(kind, seq, payload = new Uint8Array()) {
  if (payload.length > MAX_PAYLOAD) throw new RangeError('payload too long');
  const f = new Uint8Array(payload.length + 5);
  f.set([kind, seq, payload.length]); f.set(payload, 3);
  const c = crc16(f.subarray(0, -2)); f[f.length - 2] = c & 255; f[f.length - 1] = c >> 8;
  return f;
}
export function decode(f) {
  const n = f.length;
  if (n < 5 || f[2] !== n - 5 || crc16(f.subarray(0, n - 2)) !== (f[n - 2] | (f[n - 1] << 8))) return null;
  return { kind: f[0], seq: f[1], payload: f.slice(3, n - 2) };
}
export function unpack(name, b) {
  const v = new DataView(b.buffer, b.byteOffset, b.byteLength), o = {}; let i = 0;
  for (const [k, t] of STRUCTS[name]) { o[k] = t === 'u8' ? v.getUint8(i) : t === 'u16' ? v.getUint16(i, true) : t === 'i16' ? v.getInt16(i, true) : v.getUint32(i, true); i += SIZE[t]; }
  return o;
}
export function crc32(d) {
  let c = -1;
  for (const b of d) { c ^= b; for (let i = 0; i < 8; i++) c = c & 1 ? (c >>> 1) ^ 0xedb88320 : c >>> 1; }
  return ~c >>> 0;
}
/** One 4 KB page of raw signals, or null if it is damaged. ppg [unix_s, counts], acc [unix_s, x, y, z] in g, ecg [unix_s, microvolts]. */
export function decodeRawPage(b) {
  if (b.length < 28) return null;
  const h = unpack('RAW_PAGE', b), body = b.subarray(28, 28 + h.used), v = new DataView(b.buffer, b.byteOffset + 28, body.length);
  if (h.magic !== 0x31575253 || crc16(b.subarray(0, 26)) !== h.crc16 || body.length !== h.used || crc32(body) !== h.crc32) return null;
  const o = { seq: h.seq, time: h.time, uptime_ms: h.uptime_ms, ppg: [], acc: [], ecg: [] }, zero = h.time + (h.uptime_ms % 1000) / 1000;
  for (let i = 0; i < body.length;) {
    const kind = v.getUint8(i), n = v.getUint8(i + 1), dt = v.getInt16(i + 2, true); i += 4;
    for (let k = 0; k < n; k++) {
      const t = zero + (dt + k * (kind === RawKind.ECG ? 4 : 40)) / 1000;
      if (kind === RawKind.PPG) { o.ppg.push([t, v.getUint32(i, true)]); i += 4; }
      else if (kind === RawKind.ACC) { o.acc.push([t, ...[0, 2, 4].map((q) => v.getInt16(i + q, true) / 4096)]); i += 6; }
      else if (kind === RawKind.ECG) { o.ecg.push([t, v.getInt16(i, true)]); i += 2; }
      else return null;
    }
  }
  return o;
}
const u32 = (...n) => { const b = new Uint8Array(n.length * 4), v = new DataView(b.buffer); n.forEach((x, i) => v.setUint32(i * 4, x, true)); return b; };

export class BandError extends Error { constructor(code) { super(code); this.code = code; } }

export class Band extends EventTarget {
  #t; #seq = 0; #wait = new Map(); #timeout;
  constructor(transport, timeout = 5000) { super(); this.#t = transport; this.#timeout = timeout; this.damaged = 0; }
  async connect() { await this.#t.open((f) => this.#frame(f), () => this.dispatchEvent(new Event('disconnect'))); return this; }
  close() { return this.#t.close(); }
  #frame(raw) {
    const f = decode(raw);
    if (!f) { this.damaged++; return; }
    if (f.kind & REPLY) { const k = (f.kind & 127) * 256 + f.seq, w = this.#wait.get(k); if (w) { this.#wait.delete(k); w(f.payload); } return; }
    const ev = Object.keys(Evt).find((k) => Evt[k] === f.kind);
    const detail = f.kind === Evt.VITALS ? unpack('VITALS', f.payload) : f.kind === Evt.HRV ? unpack('HRV_EVENT', f.payload) : f.kind === Evt.LOG_RECORD ? unpack('LOG_RECORD', f.payload)
      : f.kind === Evt.ECG ? new Int16Array(f.payload.buffer.slice(f.payload.byteOffset, f.payload.byteOffset + f.payload.length)) : f.kind === Evt.ECG_STATE ? Object.keys(EcgState).find((k) => EcgState[k] === f.payload[0]) : f.payload;
    if (ev) this.dispatchEvent(new CustomEvent(ev.toLowerCase(), { detail }));
  }
  async request(cmd, payload) {
    this.#seq = (this.#seq + 1) & 255; const seq = this.#seq, key = cmd * 256 + seq;
    const reply = new Promise((ok, no) => {
      const t = setTimeout(() => { this.#wait.delete(key); no(new BandError('TIMEOUT')); }, this.#timeout);
      this.#wait.set(key, (p) => { clearTimeout(t); ok(p); });
    });
    await this.#t.send(encode(cmd, seq, payload));
    const p = await reply; if (p[0]) throw new BandError(NAME[p[0]] ?? String(p[0]));
    return p.slice(1);
  }
  async info() { return unpack('INFO', await this.request(Cmd.GET_INFO)); }
  setTime(d = new Date()) { const b = new Uint8Array(6), v = new DataView(b.buffer); v.setUint32(0, Math.floor(d / 1000), true); v.setInt16(4, -d.getTimezoneOffset(), true); return this.request(Cmd.SET_TIME, b); }
  haptic(effect = 1) { return this.request(Cmd.HAPTIC, Uint8Array.of(effect)); }
  /** Brightness 0 to 255 for the four lights, bottom one first. */
  light([a, b, c, d], ms = 1000) { return this.request(Cmd.LIGHT, Uint8Array.of(a, b, c, d, ms & 255, ms >> 8)); }
  /** Wake-up buzz at this Date, at most 8 days ahead. null = no alarm; also stops one that rings. Set the time first, and send it again after connecting. */
  setAlarm(d, effect = 14) { const b = new Uint8Array(5); new DataView(b.buffer).setUint32(0, d ? Math.floor(d / 1000) : 0, true); b[4] = effect; return this.request(Cmd.ALARM, b); }
  showBattery() { return this.request(Cmd.SHOW_BATTERY); }
  stream(bits) { return this.request(Cmd.STREAM, Uint8Array.of(bits)); }
  /** Start with nothing on the metal frame, then rest a finger on it within 10 s. Watch 'ecg' and 'ecg_state'. */
  startEcg(seconds = 30) { return this.request(Cmd.ECG_START, Uint8Array.of(seconds)); }
  stopEcg() { return this.request(Cmd.ECG_STOP); }
  async sync(since = 0, onProgress) {
    const r = await this.request(Cmd.LOG_INFO), v = new DataView(r.buffer, r.byteOffset, r.byteLength), start = Math.max(v.getUint32(0, true), since), total = v.getUint32(4, true) - start, out = [];
    return new Promise((ok, no) => {
      const rec = (e) => { out.push(e.detail); onProgress?.(out.length, total); };
      const end = () => { stop(); ok(out); }, gone = () => { stop(); no(new BandError('DISCONNECTED')); };
      const stop = () => { this.removeEventListener('log_record', rec); this.removeEventListener('log_end', end); this.removeEventListener('disconnect', gone); };
      this.addEventListener('log_record', rec); this.addEventListener('log_end', end); this.addEventListener('disconnect', gone);
      this.request(Cmd.LOG_READ, u32(start, 0xffffffff)).catch((e) => { stop(); no(e); });
    });
  }
  async rawInfo() { return unpack('RAW_INFO', await this.request(Cmd.RAW_INFO)); }
  /** Raw signals from page `since` on; onPage(page) for each. Keep the last seq + 1. A damaged page is left out. */
  async rawSync(since = 0, onPage) {
    const i = await this.rawInfo(), start = since > i.next ? i.first : Math.max(i.first, since); let seq = -1, len = 0, buf = new Uint8Array(4096), n = 0;
    return new Promise((ok, no) => {
      let t; const wake = () => { clearTimeout(t); t = setTimeout(() => { stop(); no(new BandError('TIMEOUT')); }, 15000); };
      const part = ({ detail: d }) => {
        wake(); const v = new DataView(d.buffer, d.byteOffset), off = v.getUint16(4, true);
        if (off === 0) { seq = v.getUint32(0, true); len = 0; }
        if (seq !== v.getUint32(0, true) || len !== off) { seq = -1; return; }
        buf.set(d.subarray(6), off); len += d.length - 6;
        const page = len >= 28 && len === 28 + (buf[20] | (buf[21] << 8)) ? decodeRawPage(buf.slice(0, len)) : null;
        if (page) { seq = -1; n++; onPage?.(page); }
      };
      const end = () => { stop(); ok(n); }, gone = () => { stop(); no(new BandError('DISCONNECTED')); };
      const stop = () => { clearTimeout(t); this.removeEventListener('raw_part', part); this.removeEventListener('raw_end', end); this.removeEventListener('disconnect', gone); };
      this.addEventListener('raw_part', part); this.addEventListener('raw_end', end); this.addEventListener('disconnect', gone); wake();
      this.request(Cmd.RAW_READ, u32(start, 0xffffffff)).catch((e) => { stop(); no(e); });
    });
  }
  rawErase() { return this.request(Cmd.RAW_ERASE, u32(0x45524153)); }
  eraseLog() { return this.request(Cmd.LOG_ERASE, u32(0x45524153)); }
}

/** Browser transport. Call connect() from a tap or click: the browser insists on it. */
export class WebBluetoothTransport {
  async open(onFrame, onClose) {
    this.device = await navigator.bluetooth.requestDevice({ filters: [{ services: [UUID.service] }] });
    this.device.addEventListener('gattserverdisconnected', onClose);
    const s = await (await this.device.gatt.connect()).getPrimaryService(UUID.service);
    this.cmd = await s.getCharacteristic(UUID.command); const evt = await s.getCharacteristic(UUID.event);
    evt.addEventListener('characteristicvaluechanged', (e) => { const v = e.target.value; onFrame(new Uint8Array(v.buffer, v.byteOffset, v.byteLength)); });
    await evt.startNotifications();
  }
  send(f) { return this.cmd.writeValueWithResponse(f); }
  close() { this.device?.gatt.disconnect(); }
}
