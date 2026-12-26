// Generated from protocol/protocol.json. Do not edit.
import 'dart:typed_data';

const int protocolVersion = 7;
const int maxPayload = 236;
const int replyBit = 128;
const String uuidService = '4c500001-6c6f-6f70-3063-6f6d6d6f6e31';
const String uuidCommand = '4c500002-6c6f-6f70-3063-6f6d6d6f6e31';
const String uuidEvent = '4c500003-6c6f-6f70-3063-6f6d6d6f6e31';

abstract final class Cmd {
  static const int getInfo = 1;
  static const int setTime = 2;
  static const int stream = 3;
  static const int ecgStart = 4;
  static const int ecgStop = 5;
  static const int haptic = 6;
  static const int light = 7;
  static const int logInfo = 8;
  static const int logRead = 9;
  static const int logErase = 10;
  static const int showBattery = 11;
  static const int rawInfo = 12;
  static const int rawRead = 13;
  static const int rawErase = 14;
  static const int alarm = 15;
  static const int spo2Start = 16;
  static const int spo2Stop = 17;
}

abstract final class Evt {
  static const int vitals = 32;
  static const int ppg = 33;
  static const int motion = 34;
  static const int ecg = 35;
  static const int logRecord = 36;
  static const int logEnd = 37;
  static const int ecgState = 38;
  static const int rawPart = 39;
  static const int rawEnd = 40;
  static const int alarmState = 41;
  static const int hrv = 42;
  static const int spo2 = 43;
}

abstract final class Status {
  static const int ok = 0;
  static const int badFrame = 1;
  static const int unknown = 2;
  static const int badArgument = 3;
  static const int refusedCharging = 4;
  static const int noSensor = 5;
  static const int busy = 6;
  static const int frameOnSkin = 7;
  static const Map<int, String> names = {
    0: 'OK',
    1: 'BAD_FRAME',
    2: 'UNKNOWN',
    3: 'BAD_ARGUMENT',
    4: 'REFUSED_CHARGING',
    5: 'NO_SENSOR',
    6: 'BUSY',
    7: 'FRAME_ON_SKIN',
  };
}

abstract final class EcgState {
  static const int recording = 1;
  static const int finished = 2;
  static const int fingerLifted = 3;
  static const int noFinger = 4;
  static const int charger = 5;
  static const Map<int, String> names = {1: 'RECORDING', 2: 'FINISHED', 3: 'FINGER_LIFTED', 4: 'NO_FINGER', 5: 'CHARGER'};
}

abstract final class Spo2State {
  static const int measuring = 1;
  static const int done = 2;
  static const int moved = 3;
  static const int weak = 4;
  static const int charger = 5;
  static const Map<int, String> names = {1: 'MEASURING', 2: 'DONE', 3: 'MOVED', 4: 'WEAK', 5: 'CHARGER'};
}

abstract final class RawKind {
  static const int ppg = 1;
  static const int acc = 2;
  static const int ecg = 3;
  static const int redIr = 4;
}

abstract final class StreamBit {
  static const int vitals = 1;
  static const int ppg = 2;
  static const int motion = 4;
}

abstract final class Flag {
  static const int charging = 1;
  static const int worn = 2;
  static const int moving = 4;
  static const int simulated = 8;
  static const int sensorFault = 16;
  static const int notCharging = 32;
  static const int asleep = 64;
}

class Info {
  const Info({
    required this.protocol,
    required this.fwMajor,
    required this.fwMinor,
    required this.flags,
    required this.batteryPct,
    required this.uptimeS,
    required this.logCount,
    required this.time,
  });

  /// Reads the first 17 bytes.
  factory Info.unpack(Uint8List bytes) {
    final d = ByteData.sublistView(bytes, 0, size);
    return Info(
      protocol: d.getUint8(0),
      fwMajor: d.getUint8(1),
      fwMinor: d.getUint8(2),
      flags: d.getUint8(3),
      batteryPct: d.getUint8(4),
      uptimeS: d.getUint32(5, Endian.little),
      logCount: d.getUint32(9, Endian.little),
      time: d.getUint32(13, Endian.little),
    );
  }

  static const int size = 17;

  Uint8List pack() {
    final d = ByteData(size);
    d.setUint8(0, protocol);
    d.setUint8(1, fwMajor);
    d.setUint8(2, fwMinor);
    d.setUint8(3, flags);
    d.setUint8(4, batteryPct);
    d.setUint32(5, uptimeS, Endian.little);
    d.setUint32(9, logCount, Endian.little);
    d.setUint32(13, time, Endian.little);
    return d.buffer.asUint8List();
  }

  final int protocol;
  final int fwMajor;
  final int fwMinor;
  final int flags;
  final int batteryPct;
  final int uptimeS;
  final int logCount;
  final int time;
}

class Vitals {
  const Vitals({
    required this.time,
    required this.hrX10,
    required this.rmssdMs,
    required this.tempC100,
    required this.steps,
    required this.confidence,
    required this.batteryPct,
    required this.flags,
  });

  /// Reads the first 17 bytes.
  factory Vitals.unpack(Uint8List bytes) {
    final d = ByteData.sublistView(bytes, 0, size);
    return Vitals(
      time: d.getUint32(0, Endian.little),
      hrX10: d.getUint16(4, Endian.little),
      rmssdMs: d.getUint16(6, Endian.little),
      tempC100: d.getInt16(8, Endian.little),
      steps: d.getUint32(10, Endian.little),
      confidence: d.getUint8(14),
      batteryPct: d.getUint8(15),
      flags: d.getUint8(16),
    );
  }

  static const int size = 17;

  Uint8List pack() {
    final d = ByteData(size);
    d.setUint32(0, time, Endian.little);
    d.setUint16(4, hrX10, Endian.little);
    d.setUint16(6, rmssdMs, Endian.little);
    d.setInt16(8, tempC100, Endian.little);
    d.setUint32(10, steps, Endian.little);
    d.setUint8(14, confidence);
    d.setUint8(15, batteryPct);
    d.setUint8(16, flags);
    return d.buffer.asUint8List();
  }

  final int time;
  final int hrX10;
  final int rmssdMs;
  final int tempC100;
  final int steps;
  final int confidence;
  final int batteryPct;
  final int flags;
}

class LogRecord {
  const LogRecord({
    required this.index,
    required this.time,
    required this.hrX10,
    required this.rmssdMs,
    required this.tempC100,
    required this.steps,
    required this.confidence,
    required this.flags,
  });

  /// Reads the first 18 bytes.
  factory LogRecord.unpack(Uint8List bytes) {
    final d = ByteData.sublistView(bytes, 0, size);
    return LogRecord(
      index: d.getUint32(0, Endian.little),
      time: d.getUint32(4, Endian.little),
      hrX10: d.getUint16(8, Endian.little),
      rmssdMs: d.getUint16(10, Endian.little),
      tempC100: d.getInt16(12, Endian.little),
      steps: d.getUint16(14, Endian.little),
      confidence: d.getUint8(16),
      flags: d.getUint8(17),
    );
  }

  static const int size = 18;

  Uint8List pack() {
    final d = ByteData(size);
    d.setUint32(0, index, Endian.little);
    d.setUint32(4, time, Endian.little);
    d.setUint16(8, hrX10, Endian.little);
    d.setUint16(10, rmssdMs, Endian.little);
    d.setInt16(12, tempC100, Endian.little);
    d.setUint16(14, steps, Endian.little);
    d.setUint8(16, confidence);
    d.setUint8(17, flags);
    return d.buffer.asUint8List();
  }

  final int index;
  final int time;
  final int hrX10;
  final int rmssdMs;
  final int tempC100;
  final int steps;
  final int confidence;
  final int flags;
}

class MotionEvent {
  const MotionEvent({required this.uptimeMs, required this.x, required this.y, required this.z});

  /// Reads the first 10 bytes.
  factory MotionEvent.unpack(Uint8List bytes) {
    final d = ByteData.sublistView(bytes, 0, size);
    return MotionEvent(
      uptimeMs: d.getUint32(0, Endian.little),
      x: d.getInt16(4, Endian.little),
      y: d.getInt16(6, Endian.little),
      z: d.getInt16(8, Endian.little),
    );
  }

  static const int size = 10;

  Uint8List pack() {
    final d = ByteData(size);
    d.setUint32(0, uptimeMs, Endian.little);
    d.setInt16(4, x, Endian.little);
    d.setInt16(6, y, Endian.little);
    d.setInt16(8, z, Endian.little);
    return d.buffer.asUint8List();
  }

  final int uptimeMs;
  final int x;
  final int y;
  final int z;
}

class HrvEvent {
  const HrvEvent({
    required this.time,
    required this.hrX10,
    required this.rmssdX10,
    required this.sdnnX10,
    required this.pnn50,
    required this.beats,
    required this.goodPct,
  });

  /// Reads the first 13 bytes.
  factory HrvEvent.unpack(Uint8List bytes) {
    final d = ByteData.sublistView(bytes, 0, size);
    return HrvEvent(
      time: d.getUint32(0, Endian.little),
      hrX10: d.getUint16(4, Endian.little),
      rmssdX10: d.getUint16(6, Endian.little),
      sdnnX10: d.getUint16(8, Endian.little),
      pnn50: d.getUint8(10),
      beats: d.getUint8(11),
      goodPct: d.getUint8(12),
    );
  }

  static const int size = 13;

  Uint8List pack() {
    final d = ByteData(size);
    d.setUint32(0, time, Endian.little);
    d.setUint16(4, hrX10, Endian.little);
    d.setUint16(6, rmssdX10, Endian.little);
    d.setUint16(8, sdnnX10, Endian.little);
    d.setUint8(10, pnn50);
    d.setUint8(11, beats);
    d.setUint8(12, goodPct);
    return d.buffer.asUint8List();
  }

  final int time;
  final int hrX10;
  final int rmssdX10;
  final int sdnnX10;
  final int pnn50;
  final int beats;
  final int goodPct;
}

class Spo2Event {
  const Spo2Event({
    required this.time,
    required this.spo2X10,
    required this.ratioX1000,
    required this.perfusionX1000,
    required this.state,
    required this.progressPct,
  });

  /// Reads the first 12 bytes.
  factory Spo2Event.unpack(Uint8List bytes) {
    final d = ByteData.sublistView(bytes, 0, size);
    return Spo2Event(
      time: d.getUint32(0, Endian.little),
      spo2X10: d.getUint16(4, Endian.little),
      ratioX1000: d.getUint16(6, Endian.little),
      perfusionX1000: d.getUint16(8, Endian.little),
      state: d.getUint8(10),
      progressPct: d.getUint8(11),
    );
  }

  static const int size = 12;

  Uint8List pack() {
    final d = ByteData(size);
    d.setUint32(0, time, Endian.little);
    d.setUint16(4, spo2X10, Endian.little);
    d.setUint16(6, ratioX1000, Endian.little);
    d.setUint16(8, perfusionX1000, Endian.little);
    d.setUint8(10, state);
    d.setUint8(11, progressPct);
    return d.buffer.asUint8List();
  }

  final int time;
  final int spo2X10;
  final int ratioX1000;
  final int perfusionX1000;
  final int state;
  final int progressPct;
}

class RawInfo {
  const RawInfo({required this.first, required this.next, required this.lost, required this.badBlocks, required this.state});

  /// Reads the first 15 bytes.
  factory RawInfo.unpack(Uint8List bytes) {
    final d = ByteData.sublistView(bytes, 0, size);
    return RawInfo(
      first: d.getUint32(0, Endian.little),
      next: d.getUint32(4, Endian.little),
      lost: d.getUint32(8, Endian.little),
      badBlocks: d.getUint16(12, Endian.little),
      state: d.getUint8(14),
    );
  }

  static const int size = 15;

  Uint8List pack() {
    final d = ByteData(size);
    d.setUint32(0, first, Endian.little);
    d.setUint32(4, next, Endian.little);
    d.setUint32(8, lost, Endian.little);
    d.setUint16(12, badBlocks, Endian.little);
    d.setUint8(14, state);
    return d.buffer.asUint8List();
  }

  final int first;
  final int next;
  final int lost;
  final int badBlocks;
  final int state;
}

class RawPage {
  const RawPage({
    required this.magic,
    required this.seq,
    required this.time,
    required this.uptimeMs,
    required this.crc32,
    required this.used,
    required this.flags,
    required this.spare,
    required this.crc16,
  });

  /// Reads the first 28 bytes.
  factory RawPage.unpack(Uint8List bytes) {
    final d = ByteData.sublistView(bytes, 0, size);
    return RawPage(
      magic: d.getUint32(0, Endian.little),
      seq: d.getUint32(4, Endian.little),
      time: d.getUint32(8, Endian.little),
      uptimeMs: d.getUint32(12, Endian.little),
      crc32: d.getUint32(16, Endian.little),
      used: d.getUint16(20, Endian.little),
      flags: d.getUint16(22, Endian.little),
      spare: d.getUint16(24, Endian.little),
      crc16: d.getUint16(26, Endian.little),
    );
  }

  static const int size = 28;

  Uint8List pack() {
    final d = ByteData(size);
    d.setUint32(0, magic, Endian.little);
    d.setUint32(4, seq, Endian.little);
    d.setUint32(8, time, Endian.little);
    d.setUint32(12, uptimeMs, Endian.little);
    d.setUint32(16, crc32, Endian.little);
    d.setUint16(20, used, Endian.little);
    d.setUint16(22, flags, Endian.little);
    d.setUint16(24, spare, Endian.little);
    d.setUint16(26, crc16, Endian.little);
    return d.buffer.asUint8List();
  }

  final int magic;
  final int seq;
  final int time;
  final int uptimeMs;
  final int crc32;
  final int used;
  final int flags;
  final int spare;
  final int crc16;
}
