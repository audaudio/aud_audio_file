// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

// The speed of the decoder on a device:
//
//   flutter test integration_test/file_speed_test.dart -d <device>

import 'dart:io';

import 'package:aud_audio_file/aud_audio_file.dart';
import 'package:aud_audio_file/testing.dart';
import 'package:aud_audio_file_example/main.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:integration_test/integration_test.dart';

void main() {
  IntegrationTestWidgetsFlutterBinding.ensureInitialized();

  testWidgets('decodes 50 times faster than real time', (tester) async {
    await tester.runAsync(() async {
      final folder = Directory.systemTemp.createTempSync('file_speed_');
      try {
        final path = '${folder.path}/chord.flac';
        final data = chord();
        await AudAudioFile.write(path, data);
        final result = AudFileBench.decode(path);
        // ignore: avoid_print
        print('AUD_FILE_SPEED $result');
        expect((await AudAudioFile.read(path)).frames, data.frames);
        expect(result.realTimeFactor, greaterThan(50));
      } finally {
        folder.deleteSync(recursive: true);
      }
    });
  });
}
