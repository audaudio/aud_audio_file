// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'dart:typed_data';

import 'package:aud_audio_file/aud_audio_file.dart';
import 'package:test/test.dart';

void main() {
  group('AudAudioData', () {
    test('has no frames without channels', () {
      expect(const AudAudioData(channels: [], sampleRate: 1).frames, 0);
    });

    test('counts the frames of a channel', () {
      final data = AudAudioData(
        channels: [Float32List(7), Float32List(7)],
        sampleRate: 48000,
      );
      expect(data.frames, 7);
    });
  });
}
