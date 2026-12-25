// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'package:aud_audio_file/aud_audio_file_ffi.dart';
import 'package:aud_audio_file/testing.dart';
import 'package:test/test.dart';

import 'test_files.dart';

void main() {
  group('AudFileBench', () {
    test('measures the speed of the decoder', () {
      final path = '${createFolder().path}/ten.flac';
      AudAudioFileFfi.writeSync(path, noise(frames: 480000));
      final result = AudFileBench.decode(path, runs: 10);
      printOnFailure('$result');
      expect(result.path, path);
      expect(result.runs, 10);
      expect(result.duration, const Duration(seconds: 10));
      expect(result.max, greaterThanOrEqualTo(result.mean));
      // The bound of the reference devices; a desktop is far above it.
      expect(result.realTimeFactor, greaterThan(50));
    });
  });
}
