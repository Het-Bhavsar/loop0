import 'dart:async';
import 'dart:typed_data';

import 'frame.dart';
import 'protocol.dart';

/// Carries whole frames to and from one band.
abstract interface class Transport {
  Future<void> open(void Function(Uint8List frame) onFrame, void Function() onClose);
  Future<void> send(Uint8List frame);
  Future<void> close();
}

/// [code] is a name from the protocol's status list, or TIMEOUT, DISCONNECTED or LINK_FAILED: the transport could not send, [cause] is its own error.
class BandError implements Exception {
  const BandError(this.code, [this.cause]);
  final String code;
  final Object? cause;
  @override
  String toString() => 'BandError($code)';
}

sealed class BandEvent {
  const BandEvent();
}

class VitalsEvent extends BandEvent {
  const VitalsEvent(this.vitals);
  final Vitals vitals;
}

class VariabilityEvent extends BandEvent {
  const VariabilityEvent(this.hrv);
  final HrvEvent hrv;
}

/// A blood oxygen reading under way, or its end. See [Band.startSpo2].
class OxygenEvent extends BandEvent {
  const OxygenEvent(this.reading);
  final Spo2Event reading;
}

class PpgSample extends BandEvent {
  const PpgSample(this.ms, this.counts);
  final int ms;
  final int counts;
}

class MotionSample extends BandEvent {
  const MotionSample(this.ms, this.x, this.y, this.z);

  /// the band's own clock, milliseconds since it started
  final int ms;

  /// acceleration in g
  final double x, y, z;
}

class EcgSamples extends BandEvent {
  const EcgSamples(this.microvolts, {this.missing = 0});
  final Int16List microvolts;

  /// Samples that were lost on the way just before these. Never join the two sides: leave a gap of this length, 250 samples a second.
  /// The band numbers its events, and the gap is worked out from the numbers. Other live signals share the numbers, so stream nothing else to
  /// get it exactly; otherwise a lost pulse reading counts as a lost block too.
  final int missing;
}

class EcgStateEvent extends BandEvent {
  const EcgStateEvent(this.state, {this.missing = 0});
  final int state;

  /// samples lost between the last block and the end of the recording
  final int missing;
}

class AlarmEvent extends BandEvent {
  const AlarmEvent(this.payload);
  final Uint8List payload;
}

class Disconnected extends BandEvent {
  const Disconnected();
}

Uint8List _u32(List<int> values) {
  final d = ByteData(values.length * 4);
  for (var i = 0; i < values.length; i++) {
    d.setUint32(i * 4, values[i], Endian.little);
  }
  return d.buffer.asUint8List();
}

/// The band's own list of alarms.
class AlarmList {
  AlarmList._(Uint8List b)
    : info = AlarmsInfo.unpack(b),
      alarms = [
        for (var i = 0; i < AlarmsInfo.unpack(b).count; i++)
          AlarmEntry.unpack(Uint8List.sublistView(b, AlarmsInfo.size + i * AlarmEntry.size)),
      ];
  final AlarmsInfo info;
  final List<AlarmEntry> alarms;

  /// when the next one rings, in unix seconds. 0: none, or nobody has told the band the time
  int get next => info.next;

  /// an alarm rings right now
  bool get rings => info.rings == 1;
}

class Band {
  Band(this._transport, {this.timeout = const Duration(seconds: 5), this.idle = const Duration(seconds: 15)});
  final Transport _transport;

  /// longest wait for the answer to a command
  final Duration timeout;

  /// longest silence in the middle of a download
  final Duration idle;
  final _events = StreamController<BandEvent>.broadcast(sync: true);
  final _frames = StreamController<Frame>.broadcast(sync: true);
  final Map<int, Completer<Uint8List>> _waiting = {};
  int _seq = 0;
  bool _open = false;
  int? _eventSeq;
  int _skipped = 0;
  bool _ecgOn = false;

  /// Log numbers that [sync] could not get, although it asked again. Empty when the last download was complete.
  List<int> missing = const [];

  /// frames that arrived damaged and were dropped
  int damaged = 0;
  Stream<BandEvent> get events => _events.stream;
  bool get isOpen => _open;

  Future<void> connect() async {
    _open = true;
    _eventSeq = null;
    try {
      await _transport.open(_receive, _lost);
    } catch (_) {
      _open = false;
      rethrow;
    }
  }

  Future<void> close() async {
    _lost();
    await _transport.close();
  }

  void _lost() {
    if (!_open) return;
    _open = false;
    final waiting = _waiting.values.toList();
    _waiting.clear();
    for (final w in waiting) {
      w.completeError(const BandError('DISCONNECTED'));
    }
    _events.add(const Disconnected());
  }

  void _receive(Uint8List raw) {
    final f = Frame.decode(raw);
    if (f == null) {
      damaged++;
      return;
    }
    if (f.kind & replyBit != 0) {
      _waiting.remove((f.kind & 127) << 8 | f.seq)?.complete(f.payload);
      return;
    }
    final last = _eventSeq;
    if (last != null) _skipped += (f.seq - last - 1) & 255;
    _eventSeq = f.seq;
    _frames.add(f);
    final p = f.payload;
    switch (f.kind) {
      case Evt.vitals when p.length >= Vitals.size:
        _events.add(VitalsEvent(Vitals.unpack(p)));
      case Evt.hrv when p.length >= HrvEvent.size:
        _events.add(VariabilityEvent(HrvEvent.unpack(p)));
      case Evt.spo2 when p.length >= Spo2Event.size:
        _events.add(OxygenEvent(Spo2Event.unpack(p)));
      case Evt.ppg when p.length >= 8:
        final d = ByteData.sublistView(p);
        _events.add(PpgSample(d.getUint32(0, Endian.little), d.getUint32(4, Endian.little)));
      case Evt.ecg:
        final d = ByteData.sublistView(p), lost = _ecgLost();
        _ecgOn = true;
        _events.add(EcgSamples(Int16List.fromList([for (var i = 0; i + 1 < p.length; i += 2) d.getInt16(i, Endian.little)]), missing: lost));
      case Evt.motion when p.length >= MotionEvent.size:
        final m = MotionEvent.unpack(p);
        _events.add(MotionSample(m.uptimeMs, m.x / 4096, m.y / 4096, m.z / 4096));
      case Evt.ecgState when p.isNotEmpty:
        final lost = _ecgLost(), on = _ecgOn;
        _ecgOn = p[0] == EcgState.recording;
        _events.add(EcgStateEvent(p[0], missing: on ? lost : 0));
      case Evt.alarmState:
        _events.add(AlarmEvent(p));
    }
  }

  /// Samples lost since the last block. Before the first block, one lost event is the note that the recording runs.
  int _ecgLost() {
    final n = _ecgOn || _skipped == 0 ? _skipped : _skipped - 1;
    _skipped = 0;
    return n * _ecgBlock;
  }

  static const int _ecgBlock = 32;

  /// Sends one command and returns the reply without its status byte. Throws [BandError], also for an error of the transport.
  Future<Uint8List> request(int command, [List<int> payload = const []]) async {
    if (!_open) throw const BandError('DISCONNECTED');
    _seq = (_seq + 1) & 255;
    final key = command << 8 | _seq, done = Completer<Uint8List>();
    _waiting[key] = done;
    // the reply may fail before anyone waits for it, while the frame is still being sent
    done.future.ignore();
    try {
      await _transport.send(Frame(command, _seq, Uint8List.fromList(payload)).encode()).timeout(timeout);
      final reply = await done.future.timeout(timeout);
      if (reply.isEmpty) throw const BandError('BAD_FRAME');
      if (reply[0] != Status.ok) throw BandError(Status.names[reply[0]] ?? '${reply[0]}');
      return Uint8List.sublistView(reply, 1);
    } on TimeoutException {
      throw const BandError('TIMEOUT');
    } on BandError {
      rethrow;
    } catch (e) {
      throw BandError('LINK_FAILED', e);
    } finally {
      _waiting.remove(key);
    }
  }

  /// A band with older firmware sends a shorter INFO. What it does not have is 0; look at [Info.protocol] first.
  Future<Info> info() async {
    final b = await request(Cmd.getInfo);
    return Info.unpack(b.length >= Info.size ? b : (Uint8List(Info.size)..setAll(0, b)));
  }

  /// Without arguments: the clock of this device and its time zone. [east] is another time zone for the alarms, as the time to add to UTC.
  Future<void> setTime([DateTime? time, Duration? east]) {
    final t = time ?? DateTime.now(), d = ByteData(6);
    d.setUint32(0, t.millisecondsSinceEpoch ~/ 1000, Endian.little);
    d.setInt16(4, (east ?? t.timeZoneOffset).inMinutes, Endian.little);
    return request(Cmd.setTime, d.buffer.asUint8List());
  }

  Future<void> haptic([int effect = 1]) => request(Cmd.haptic, [effect]);

  /// Brightness 0 to 255 for the four lights, bottom one first.
  Future<void> light(List<int> levels, {int ms = 1000}) => request(Cmd.light, [...levels.take(4), ms & 255, ms >> 8]);

  /// Wake-up buzz, at most 8 days ahead. null = no alarm, and stops one that rings. Set the time first, and send it again after connecting.
  Future<void> setAlarm(DateTime? at, {int effect = 14}) => request(Cmd.alarm, [
    ..._u32([at == null ? 0 : at.millisecondsSinceEpoch ~/ 1000]),
    effect,
  ]);

  /// Up to 8 alarms that the band keeps by itself, in place of its old list; an empty one clears it. Days: the sum of 1 Monday, 2 Tuesday,
  /// 4 Wednesday ... 64 Sunday; 0 = rings once, then it is gone. They go by the time zone of [setTime]: set the time first, and send the list
  /// again after connecting. A new list does not stop an alarm that rings, `setAlarm(null)` does. Older firmware: [BandError] UNKNOWN.
  Future<AlarmList> setAlarms(List<AlarmEntry> alarms) async => AlarmList._(await request(Cmd.alarms, [alarms.length, for (final a in alarms) ...a.pack()]));

  /// What the band holds now, and when the next one rings.
  Future<AlarmList> alarms() async => AlarmList._(await request(Cmd.alarms));

  Future<void> showBattery() => request(Cmd.showBattery);

  /// The band answers, then starts again half a second later, and the link ends. Connect again, and set the time and the alarm: it forgets both.
  /// Minutes, raw signals and pairing stay. An update that waits goes in, and one still on trial goes out again.
  /// Throws BUSY during a reading, and for a band with the update service also under 30 % battery off the charger. UNKNOWN from firmware 0.12.2 or older.
  Future<void> restart() => request(Cmd.restart);
  Future<void> stream(int bits) => request(Cmd.stream, [bits]);

  /// Start with nothing on the metal pad in the band's side, then rest a finger on it within 10 s. Watch [EcgSamples] and [EcgStateEvent].
  Future<void> startEcg([int seconds = 30]) {
    _ecgOn = false;
    _skipped = 0;
    return request(Cmd.ecgStart, [seconds]);
  }

  Future<void> stopEcg() => request(Cmd.ecgStop);

  /// Blood oxygen, 35 s with the arm still. Watch [OxygenEvent]. An estimate, not calibrated: it can be wrong by many per cent.
  Future<void> startSpo2() => request(Cmd.spo2Start);
  Future<void> stopSpo2() => request(Cmd.spo2Stop);

  /// First and next index in the minute log.
  Future<(int, int)> logRange() async {
    final d = ByteData.sublistView(await request(Cmd.logInfo));
    return (d.getUint32(0, Endian.little), d.getUint32(4, Endian.little));
  }

  /// Minute records from index [since] on, at most [count]. Keep the last index + 1 for the next time. A [since] beyond the end means another
  /// band, or an erased log: it starts again from the first record. Records lost on the way are asked for again; [missing] has what never came.
  Future<List<LogRecord>> sync({int since = 0, int count = 0xFFFFFFFF, void Function(int done, int total)? onProgress}) async {
    missing = const [];
    final (first, next) = await logRange();
    final start = since > next ? first : (since > first ? since : first), end = next - start < count ? next : start + count;
    final got = <int, LogRecord>{};
    for (var ask = [for (var i = start; i < end; i++) i]; ask.isNotEmpty;) {
      final before = got.length, from = ask.first, to = ask.last + 1;
      try {
        await _download(Cmd.logRead, _u32([from, to - from]), const [Evt.logRecord], Evt.logEnd, (f) {
          final r = LogRecord.unpack(f.payload);
          if (r.index < start || r.index >= end) return;
          got[r.index] = r;
          onProgress?.call(got.length, end - start);
        });
      } on BandError catch (e) {
        if (e.code != 'TIMEOUT' || got.length == before) rethrow; // only the end of the download was lost
      }
      ask = [
        for (final i in ask)
          if (!got.containsKey(i)) i,
      ];
      if (got.length > before) continue;
      missing = ask;
      break;
    }
    return [for (final i in got.keys.toList()..sort()) got[i]!];
  }

  Future<RawInfo> rawInfo() async => RawInfo.unpack(await request(Cmd.rawInfo));

  /// Raw signals from page [since] on, one page at a time. Keep the last seq + 1. A damaged page is left out. Returns the number of good pages.
  Future<int> rawSync({int since = 0, required void Function(RawSignals page) onPage}) async {
    final i = await rawInfo(), start = since > i.next ? i.first : (since > i.first ? since : i.first), buffer = Uint8List(4096);
    var seq = -1, length = 0, pages = 0;
    await _download(Cmd.rawRead, _u32([start, 0xFFFFFFFF]), const [Evt.rawPart], Evt.rawEnd, (f) {
      if (f.payload.length < 6) return;
      final p = f.payload, d = ByteData.sublistView(p), s = d.getUint32(0, Endian.little), offset = d.getUint16(4, Endian.little);
      if (offset == 0) (seq, length) = (s, 0);
      if (seq != s || length != offset || offset + p.length - 6 > buffer.length) {
        seq = -1;
        return;
      }
      buffer.setAll(offset, Uint8List.sublistView(p, 6));
      length += p.length - 6;
      if (length < RawPage.size || length != RawPage.size + (buffer[20] | buffer[21] << 8)) return;
      seq = -1;
      final page = RawSignals.decode(Uint8List.fromList(Uint8List.sublistView(buffer, 0, length)));
      if (page == null) return;
      pages++;
      onPage(page);
    });
    return pages;
  }

  /// Sends [command] and hands over every frame of these [kinds] until [end]. Fails when none of them arrives for [idle], even if live readings go on, or when the band goes away.
  Future<void> _download(int command, List<int> payload, List<int> kinds, int end, void Function(Frame) onFrame) async {
    final done = Completer<void>();
    done.future.ignore();
    late Timer quiet;
    void fail(Object e) => done.isCompleted ? null : done.completeError(e);
    Timer watch() => Timer(idle, () => fail(const BandError('TIMEOUT')));
    quiet = watch();
    final frames = _frames.stream.listen((f) {
      if (f.kind != end && !kinds.contains(f.kind)) return;
      quiet.cancel();
      quiet = watch();
      if (f.kind == end) {
        if (!done.isCompleted) done.complete();
      } else {
        try {
          onFrame(f);
        } catch (e) {
          fail(e);
        }
      }
    });
    final gone = events.listen((e) => e is Disconnected ? fail(const BandError('DISCONNECTED')) : null);
    try {
      await request(command, payload);
      await done.future;
    } finally {
      quiet.cancel();
      await frames.cancel();
      await gone.cancel();
    }
  }

  static const int _really = 0x45524153;

  /// Deletes the minute log on the band.
  Future<void> eraseLog() => request(Cmd.logErase, _u32([_really]));

  /// Deletes the raw signals on the band.
  Future<void> rawErase() => request(Cmd.rawErase, _u32([_really]));
}
