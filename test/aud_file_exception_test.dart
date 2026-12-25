// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'package:aud_audio_core/aud_audio_core.dart';
import 'package:aud_audio_file/aud_audio_file.dart';
import 'package:test/test.dart';

void main() {
  group('AudFileException', () {
    test('names the code and the path', () {
      expect(AudFileException.check(5, 'read', 'a.wav'), 5);
      try {
        AudFileException.check(AUD_ERROR_FORMAT, 'read', 'a.wav');
        fail('no exception');
      } on AudFileException catch (e) {
        expect(e.name, 'AUD_ERROR_FORMAT');
        expect(
          '$e',
          'AudFileException: Could not read a.wav: AUD_ERROR_FORMAT',
        );
      }
    });
  });
}
