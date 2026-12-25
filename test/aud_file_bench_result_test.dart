// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'package:aud_audio_file/testing.dart';
import 'package:test/test.dart';

void main() {
  group('AudFileBenchResult', () {
    test('reports itself', () {
      const result = AudFileBenchResult(
        path: 'a.flac',
        duration: Duration(seconds: 10),
        runs: 5,
        mean: Duration(milliseconds: 10),
        max: Duration(milliseconds: 12),
      );
      expect(
        '$result',
        'a.flac: 1000 times real time, mean 10000 µs, max 12000 µs',
      );
      expect(result.toJson(), {
        'path': 'a.flac',
        'durationUs': 10000000,
        'runs': 5,
        'meanUs': 10000,
        'maxUs': 12000,
        'realTimeFactor': 1000.0,
      });
    });
  });
}
