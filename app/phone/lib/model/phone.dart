import 'package:flutter/services.dart';

const _phone = MethodChannel('open.loop0/phone');

/// Keeps the screen on while something runs that ends when the phone locks. A few lines in MainActivity.kt and AppDelegate.swift.
void keepScreenOn(bool on) => _phone.invokeMethod<void>('screenOn', on).ignore();

/// The firmware this app was built with, or null. See assets/firmware/README.txt.
Future<Uint8List?> firmwareInApp() async {
  try {
    return Uint8List.sublistView(await rootBundle.load('assets/firmware/loop0.signed.bin'));
  } catch (_) {
    return null;
  }
}
