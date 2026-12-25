// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'package:aud_audio_file/aud_audio_file.dart';
import 'package:aud_audio_file/src/aud_audio_file_stub.dart' as stub;
import 'package:test/test.dart';

void main() {
  group('aud_audio_file_stub.dart', () {
    test('throws in every call', () {
      const data = AudAudioData(channels: [], sampleRate: 48000);
      for (final call in [
        () => stub.info('a'),
        () => stub.read('a'),
        () => stub.blocks('a'),
        () => stub.write('a', data),
        () => stub.create('a', sampleRate: 48000, channels: 1),
      ]) {
        expect(call, throwsUnsupportedError);
      }
    });
  });
}
