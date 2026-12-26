import 'dart:async';
import 'dart:io';

import 'package:flutter/foundation.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:loop0/loop0.dart';
import 'package:loop0_app/model/app_model.dart';
import 'package:loop0_app/model/ble_radio.dart';
import 'package:loop0_app/model/radio.dart';
import 'package:loop0_app/model/store.dart';
import 'package:universal_ble/universal_ble.dart';

/// Stands where the phone's own Bluetooth is: everything of universal_ble above it is the real thing.
class FakePlatform extends UniversalBlePlatform {
  final List<String> calls = [];
  AvailabilityState state = AvailabilityState.poweredOn;
  bool allowed = true, paired = false, updates = true, connects = true;
  int mtu = 247;
  Object? writeError;
  Uint8List? written;

  @override
  Future<void> requestPermissions({bool withAndroidFineLocation = false}) async => allowed ? null : throw Exception('no');
  @override
  Future<AvailabilityState> getBluetoothAvailabilityState() async => state;
  @override
  Future<void> connect(String deviceId, {bool autoConnect = false, Duration? connectionTimeout, ConnectionPlatformConfig? platformConfig}) async {
    calls.add('connect');
    scheduleMicrotask(() => updateConnection(deviceId, connects, connects ? null : 'GATT 133'));
  }

  @override
  Future<void> disconnect(String deviceId) async {
    calls.add('disconnect');
    scheduleMicrotask(() => updateConnection(deviceId, false));
  }

  @override
  Future<List<BleService>> discoverServices(String deviceId, bool withDescriptors, {DiscoverServicesPlatformConfig? platformConfig}) async {
    calls.add('discover');
    return [BleService(uuidService, []), if (updates) BleService(uuidSmpService, [])];
  }

  @override
  Future<int> requestMtu(String deviceId, int expectedMtu) async => mtu;
  @override
  Future<bool> isPaired(String deviceId) async => paired;
  @override
  Future<bool> pair(String deviceId) async {
    calls.add('pair');
    return paired = true;
  }

  @override
  Future<void> setNotifiable(String deviceId, String service, String characteristic, BleInputProperty p) async =>
      calls.add('${p == BleInputProperty.disabled ? 'stop' : 'listen'} $characteristic');
  @override
  Future<void> writeValue(String deviceId, String service, String characteristic, Uint8List value, BleOutputProperty p) async {
    if (writeError case final e?) throw e;
    calls.add('write $characteristic ${p.name}');
    written = value;
  }

  @override
  Future<void> startScan({ScanFilter? scanFilter, PlatformConfig? platformConfig}) async {
    calls.add('scan ${scanFilter?.withServices}');
    scheduleMicrotask(() => updateScanResult(BleDevice(deviceId: 'x', name: 'LOOP0', rssi: -51)));
  }

  @override
  Future<void> stopScan() async => calls.add('stop scan');
  @override
  Future<bool> isScanning() async => false;
  @override
  dynamic noSuchMethod(Invocation i) => super.noSuchMethod(i);
}

void main() {
  late FakePlatform p;
  final r = BleRadio();
  setUp(() {
    debugDefaultTargetPlatformOverride = TargetPlatform.android;
    addTearDown(() => debugDefaultTargetPlatformOverride = null);
    UniversalBle.setInstance(p = FakePlatform());
  });

  test('says what is wrong with Bluetooth', () async {
    expect(await r.prepare(), RadioState.ready);
    p.state = AvailabilityState.poweredOff;
    expect(await r.prepare(), RadioState.off);
    p.state = AvailabilityState.unauthorized;
    expect(await r.prepare(), RadioState.denied);
    p.state = AvailabilityState.unsupported;
    expect(await r.prepare(), RadioState.missing);
    p.allowed = false;
    expect(await r.prepare(), RadioState.denied);
  });

  test('looks only for bands, and stops looking', () async {
    final f = await r.search().first;
    expect((f.id, f.strength), ('x', -51));
    await Future<void>.delayed(Duration.zero);
    expect(p.calls, ['scan [$uuidService]', 'stop scan']);
  });

  test('connects, pairs, listens, and carries frames both ways', () async {
    final l = r.band('x'), got = <Uint8List>[];
    var gone = 0;
    await l.open(got.add, () => gone++);
    expect(p.calls, ['connect', 'discover', 'pair', 'listen $uuidEvent']);
    p.updateCharacteristicValue('x', uuidEvent, Uint8List.fromList([1, 2, 3]), null);
    await Future<void>.delayed(Duration.zero);
    expect(got, [
      [1, 2, 3],
    ]);
    await l.send(Uint8List.fromList([9, 8]));
    expect(p.calls.last, 'write $uuidCommand withResponse');
    expect(p.written, [9, 8]);
    await l.close();
    expect((p.calls.last, gone), ('disconnect', 0));
  });

  test('a lost link is reported once, and closing it afterwards leaves the next connection alone', () async {
    final l = r.band('x');
    var gone = 0;
    await l.open((_) {}, () => gone++);
    p.updateConnection('x', false);
    await Future<void>.delayed(Duration.zero);
    expect(gone, 1);
    final next = r.band('x');
    await next.open((_) {}, () => gone++);
    await l.close();
    await Future<void>.delayed(Duration.zero);
    expect(p.calls, isNot(contains('disconnect')));
    expect(gone, 1);
  });

  test('errors of the library: the app goes on trying, and a failed write is an error of the band kit', () async {
    p.connects = false;
    final home = Directory.systemTemp.createTempSync('loop0_ble'), s = Store(home);
    await s.load();
    await s.set({'band': 'x'});
    final m = AppModel(radio: r, store: s, retry: const Duration(milliseconds: 20), firmware: () async => null, awake: (_) {})..start();
    for (var i = 0; i < 200 && p.calls.where((c) => c == 'connect').length < 3; i++) {
      await Future<void>.delayed(const Duration(milliseconds: 10));
    }
    expect(p.calls.where((c) => c == 'connect').length, greaterThanOrEqualTo(3));
    await m.shut();
    m.dispose();
    home.deleteSync(recursive: true);
    p.connects = true;
    final b = Band(r.band('x'));
    await b.connect();
    p.writeError = UniversalBleException(code: UniversalBleErrorCode.writeFailed, message: 'GATT 133');
    await expectLater(b.info(), throwsA(isA<BandError>().having((e) => e.code, 'code', 'LINK_FAILED')));
  });

  test('the way to the update service: its own characteristic, without response, as long as the phone allows', () async {
    final l = r.band('x'), got = <Uint8List>[];
    await l.open((_) {}, () {});
    final u = l.update!;
    expect(u.packet, 244);
    await u.open(got.add);
    expect(p.calls.last, 'listen $uuidSmp');
    await u.send(Uint8List.fromList([1]));
    expect(p.calls.last, 'write $uuidSmp withoutResponse');
    p.updateCharacteristicValue('x', uuidSmp, Uint8List.fromList([7]), null);
    await Future<void>.delayed(Duration.zero);
    expect(got.single, [7]);

    p
      ..updates = false
      ..mtu = 23;
    final old = r.band('x');
    await old.open((_) {}, () {});
    expect(old.update!.packet, 20);
    await expectLater(BandUpdater(old.update!).open(), throwsA(isA<UpdateError>().having((e) => e.code, 'code', 'NOT_SUPPORTED')));
  });
}
