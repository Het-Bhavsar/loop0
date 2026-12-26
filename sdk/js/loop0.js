// LOOPØ band SDK for the browser (Web Bluetooth) and Node. No dependencies.
import { Cmd, EcgState, Evt, Flag, MAX_PAYLOAD, REPLY, RawKind, STRUCTS, Spo2State, Status, Stream, UUID } from './protocol.js';
export { Cmd, EcgState, Evt, Flag, RawKind, Spo2State, Status, Stream, UUID };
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
/** One 4 KB page of raw signals, or null if it is damaged. ppg [unix_s, counts], acc [unix_s, x, y, z] in g, ecg [unix_s, microvolts], red_ir [unix_s, red, infrared]. */
export function decodeRawPage(b) {
  if (b.length < 28) return null;
  const h = unpack('RAW_PAGE', b), body = b.subarray(28, 28 + h.used), v = new DataView(b.buffer, b.byteOffset + 28, body.length);
  if (h.magic !== 0x31575253 || crc16(b.subarray(0, 26)) !== h.crc16 || body.length !== h.used || crc32(body) !== h.crc32) return null;
  const o = { seq: h.seq, time: h.time, uptime_ms: h.uptime_ms, ppg: [], acc: [], ecg: [], red_ir: [] }, zero = h.time + (h.uptime_ms % 1000) / 1000;
  for (let i = 0; i < body.length;) {
    const kind = v.getUint8(i), n = v.getUint8(i + 1), dt = v.getInt16(i + 2, true); i += 4;
    for (let k = 0; k < n; k++) {
      const t = zero + (dt + k * (kind === RawKind.ECG ? 4 : 40)) / 1000;
      if (kind === RawKind.PPG) { o.ppg.push([t, v.getUint32(i, true)]); i += 4; }
      else if (kind === RawKind.ACC) { o.acc.push([t, ...[0, 2, 4].map((q) => v.getInt16(i + q, true) / 4096)]); i += 6; }
      else if (kind === RawKind.ECG) { o.ecg.push([t, v.getInt16(i, true)]); i += 2; }
      else if (kind === RawKind.RED_IR) { o.red_ir.push([t, v.getUint32(i, true), v.getUint32(i + 4, true)]); i += 8; }
      else return null;
    }
  }
  return o;
}
const u32 = (...n) => { const b = new Uint8Array(n.length * 4), v = new DataView(b.buffer); n.forEach((x, i) => v.setUint32(i * 4, x, true)); return b; };

/** code: a name from the protocol's status list, or TIMEOUT, DISCONNECTED, or LINK_FAILED when the transport could not send (its own error is the cause). */
export class BandError extends Error { constructor(code, cause) { super(code, { cause }); this.code = code; } }
const ECG_BLOCK = 32;

export class Band extends EventTarget {
  #t; #seq = 0; #wait = new Map(); #timeout; #idle; #open = false; #evtSeq = null; #skipped = 0; #ecgOn = false; #oxygenEnd = null;
  /** timeout: longest wait for an answer. idle: longest silence in a download. Milliseconds, both end in BandError TIMEOUT. */
  constructor(transport, timeout = 5000, idle = 15000) { super(); this.#t = transport; this.#timeout = timeout; this.#idle = idle; this.damaged = 0; this.missing = []; this.ecgMissing = 0; }
  async connect() {
    this.#open = true; this.#evtSeq = null;
    try { await this.#t.open((f) => this.#frame(f), () => this.#lost()); } catch (e) { this.#open = false; throw e; }
    return this;
  }
  close() { this.#lost(); return this.#t.close(); }
  #lost() {
    if (!this.#open) return;
    this.#open = false; const all = [...this.#wait.values()]; this.#wait.clear();
    for (const w of all) w.no(new BandError('DISCONNECTED'));
    this.dispatchEvent(new Event('disconnect'));
  }
  /** Samples lost since the last block. Before the first block, one lost event is the note that the recording runs. */
  #ecgLost() { const n = this.#ecgOn || !this.#skipped ? this.#skipped : this.#skipped - 1; this.#skipped = 0; return n * ECG_BLOCK; }
  #frame(raw) {
    const f = decode(raw);
    if (!f) { this.damaged++; return; }
    const p = f.payload;
    if (f.kind & REPLY) { const k = (f.kind & 127) * 256 + f.seq, w = this.#wait.get(k); if (w) { this.#wait.delete(k); w.ok(p); } return; }
    if (this.#evtSeq !== null) this.#skipped += (f.seq - this.#evtSeq - 1) & 255;
    this.#evtSeq = f.seq;
    const ev = Object.keys(Evt).find((k) => Evt[k] === f.kind); let detail = p;
    if (['VITALS', 'LOG_RECORD'].includes(ev)) detail = unpack(ev, p);
    else if (ev === 'HRV' || ev === 'SPO2') detail = unpack(`${ev}_EVENT`, p);
    else if (ev === 'MOTION') { detail = unpack('MOTION_EVENT', p); for (const k of ['x', 'y', 'z']) detail[k] /= 4096; }
    else if (ev === 'ECG') { detail = new Int16Array(p.buffer.slice(p.byteOffset, p.byteOffset + p.length)); detail.missing = this.#ecgLost(); this.#ecgOn = true; this.ecgMissing += detail.missing; }
    else if (ev === 'ECG_STATE') {
      detail = Object.keys(EcgState).find((k) => EcgState[k] === p[0]); const lost = this.#ecgLost();
      if (this.#ecgOn) this.ecgMissing += lost;
      this.#ecgOn = p[0] === EcgState.RECORDING;
    }
    if (ev) this.dispatchEvent(new CustomEvent(ev.toLowerCase(), { detail }));
  }
  async request(cmd, payload) {
    if (!this.#open) throw new BandError('DISCONNECTED');
    this.#seq = (this.#seq + 1) & 255; const key = cmd * 256 + this.#seq; let t;
    const reply = new Promise((ok, no) => { this.#wait.set(key, { ok, no }); t = setTimeout(() => no(new BandError('TIMEOUT')), this.#timeout); });
    reply.catch(() => {}); // it may fail while the frame is still being sent
    try {
      await Promise.race([reply, Promise.resolve(this.#t.send(encode(cmd, this.#seq, payload)))]);
      const p = await reply;
      if (!p.length) throw new BandError('BAD_FRAME');
      if (p[0]) throw new BandError(NAME[p[0]] ?? String(p[0]));
      return p.slice(1);
    } catch (e) { throw e instanceof BandError || e instanceof RangeError ? e : new BandError(this.#open ? 'LINK_FAILED' : 'DISCONNECTED', e); } finally { clearTimeout(t); this.#wait.delete(key); }
  }
  /** Sends a command and hands every `kind` event to onPart until `end`. Fails when none of them comes for the idle time, even if live readings go on, or when the link is lost. */
  #download(cmd, payload, kind, end, onPart) {
    return new Promise((ok, no) => {
      let t; const wake = () => { clearTimeout(t); t = setTimeout(() => fail(new BandError('TIMEOUT')), this.#idle); };
      const stop = () => { clearTimeout(t); this.removeEventListener(kind, part); this.removeEventListener(end, done); this.removeEventListener('disconnect', gone); };
      const fail = (e) => { stop(); no(e); }, done = () => { stop(); ok(); }, gone = () => fail(new BandError('DISCONNECTED')), part = (e) => { wake(); try { onPart(e.detail); } catch (x) { fail(x); } };
      this.addEventListener(kind, part); this.addEventListener(end, done); this.addEventListener('disconnect', gone); wake();
      this.request(cmd, payload).catch(fail);
    });
  }
  /** A band with older firmware sends a shorter INFO. What it does not have is 0; look at `protocol` first. */
  async info() { const p = await this.request(Cmd.GET_INFO), b = new Uint8Array(Math.max(32, p.length)); b.set(p); return unpack('INFO', b); }
  setTime(d = new Date()) { const b = new Uint8Array(6), v = new DataView(b.buffer); v.setUint32(0, Math.floor(d / 1000), true); v.setInt16(4, -d.getTimezoneOffset(), true); return this.request(Cmd.SET_TIME, b); }
  haptic(effect = 1) { return this.request(Cmd.HAPTIC, Uint8Array.of(effect)); }
  /** Brightness 0 to 255 for the four lights, bottom one first. */
  light([a, b, c, d], ms = 1000) { return this.request(Cmd.LIGHT, Uint8Array.of(a, b, c, d, ms & 255, ms >> 8)); }
  /** Wake-up buzz at this Date, at most 8 days ahead. null = no alarm; also stops one that rings. Set the time first, and send it again after connecting. */
  setAlarm(d, effect = 14) { const b = new Uint8Array(5); new DataView(b.buffer).setUint32(0, d ? Math.floor(d / 1000) : 0, true); b[4] = effect; return this.request(Cmd.ALARM, b); }
  showBattery() { return this.request(Cmd.SHOW_BATTERY); }
  stream(bits) { return this.request(Cmd.STREAM, Uint8Array.of(bits)); }
  /** Start with nothing on the metal frame, then rest a finger on it within 10 s. Watch 'ecg' and 'ecg_state'.
   * The Int16Array of an 'ecg' event has `missing`: samples lost on the way just before it. Never join the two sides, leave a gap of that length. ecgMissing is the total.
   * The gap comes from the numbers of the band's events, which other live signals share: stream nothing else to get it exactly. */
  startEcg(seconds = 30) { this.#ecgOn = false; this.#skipped = 0; this.ecgMissing = 0; return this.request(Cmd.ECG_START, Uint8Array.of(seconds)); }
  stopEcg() { return this.request(Cmd.ECG_STOP); }
  /** Blood oxygen, 35 s with the arm still. AN ESTIMATE, NOT CALIBRATED: it can be wrong by many per cent, never use it to decide about health.
   * Resolves to { state, percent, ratio, perfusionPct }; percent is null unless state is 'DONE' (or MOVED, WEAK, CHARGER, and STOPPED after stopSpo2). */
  async spo2(onProgress) {
    if (this.#oxygenEnd) throw new BandError('BUSY');
    return new Promise((ok, no) => {
      let t; const wake = () => { clearTimeout(t); t = setTimeout(() => { stop(); no(new BandError('TIMEOUT')); }, this.#idle); };
      const on = ({ detail: d }) => {
        wake(); if (d.state === Spo2State.MEASURING) { onProgress?.(d.progress_pct); return; }
        stop(); const good = d.state === Spo2State.DONE;
        ok({ state: Object.keys(Spo2State).find((k) => Spo2State[k] === d.state), percent: good ? d.spo2_x10 / 10 : null, ratio: good ? d.ratio_x1000 / 1000 : null, perfusionPct: good ? d.perfusion_x1000 / 1000 : null });
      };
      const gone = () => { stop(); no(new BandError('DISCONNECTED')); };
      const stop = () => { clearTimeout(t); this.#oxygenEnd = null; this.removeEventListener('spo2', on); this.removeEventListener('disconnect', gone); };
      this.#oxygenEnd = () => { stop(); ok({ state: 'STOPPED', percent: null, ratio: null, perfusionPct: null }); };
      this.addEventListener('spo2', on); this.addEventListener('disconnect', gone); wake();
      this.request(Cmd.SPO2_START).catch((e) => { stop(); no(e); });
    });
  }
  /** Ends the running spo2() at once, so that it cannot take the result of the next one. */
  stopSpo2() { this.#oxygenEnd?.(); return this.request(Cmd.SPO2_STOP); }
  /** Every stored minute from `since` on. Keep the last index + 1 for the next time. A `since` beyond the end means another band, or an erased log: it starts again from the first
   * record. Records lost on the way are asked for again; `missing` has the numbers that never came. */
  async sync(since = 0, onProgress) {
    this.missing = []; const r = await this.request(Cmd.LOG_INFO), v = new DataView(r.buffer, r.byteOffset, r.byteLength), first = v.getUint32(0, true), end = v.getUint32(4, true);
    const start = since > end ? first : Math.max(first, since), got = new Map(); let ask = Array.from({ length: end - start }, (_, i) => start + i);
    while (ask.length) {
      const before = got.size, a = ask[0], n = ask.at(-1) + 1 - a;
      try {
        await this.#download(Cmd.LOG_READ, u32(a, n), 'log_record', 'log_end', (d) => { if (d.index >= start && d.index < end) { got.set(d.index, d); onProgress?.(got.size, end - start); } });
      } catch (e) { if (e.code !== 'TIMEOUT' || got.size === before) throw e; } // else only the end of the download was lost
      ask = ask.filter((i) => !got.has(i));
      if (got.size === before) { this.missing = ask; break; }
    }
    return [...got.values()].sort((a, b) => a.index - b.index);
  }
  async rawInfo() { return unpack('RAW_INFO', await this.request(Cmd.RAW_INFO)); }
  /** Raw signals from page `since` on; onPage(page) for each. Keep the last seq + 1. A damaged page is left out. */
  async rawSync(since = 0, onPage) {
    const i = await this.rawInfo(), start = since > i.next ? i.first : Math.max(i.first, since), buf = new Uint8Array(4096); let seq = -1, len = 0, n = 0;
    await this.#download(Cmd.RAW_READ, u32(start, 0xffffffff), 'raw_part', 'raw_end', (d) => {
      const v = new DataView(d.buffer, d.byteOffset), off = v.getUint16(4, true);
      if (off === 0) { seq = v.getUint32(0, true); len = 0; }
      if (seq !== v.getUint32(0, true) || len !== off) { seq = -1; return; }
      buf.set(d.subarray(6), off); len += d.length - 6;
      const page = len >= 28 && len === 28 + (buf[20] | (buf[21] << 8)) ? decodeRawPage(buf.slice(0, len)) : null;
      if (page) { seq = -1; n++; onPage?.(page); }
    });
    return n;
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
