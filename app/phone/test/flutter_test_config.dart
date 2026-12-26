import 'dart:async';
import 'dart:io';

import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';

/// The tests draw with the app's own fonts, not with the grey boxes Flutter uses otherwise.
Future<void> testExecutable(FutureOr<void> Function() run) async {
  LiveTestWidgetsFlutterBinding.ensureInitialized();
  for (final (name, file) in [('Red Hat Display', 'RedHatDisplay'), ('Red Hat Text', 'RedHatText')]) {
    await (FontLoader(name)..addFont(Future.value(ByteData.sublistView(File('fonts/$file.ttf').readAsBytesSync())))).load();
  }
  await run();
}
