// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'dart:io';

import 'package:aud_audio_file/aud_audio_file.dart';
import 'package:test/test.dart';

import 'test_files.dart';

void main() {
  group('AudAudioFileInfo', () {
    test('tells the loops of a WAV file', () async {
      final path = '${createFolder().path}/loops.wav';
      File(path).writeAsBytesSync(
        wav24(
          noise(frames: 1000),
          loops: const [
            AudAudioFileLoop(start: 100, end: 499, count: 0),
            AudAudioFileLoop(start: 600, end: 899, count: 3),
          ],
        ),
      );
      final info = await AudAudioFile.info(path);
      expect(info.format, AudAudioFileFormat.wav);
      expect(info.bitsPerSample, 24);
      expect(info.loops.map((loop) => '$loop'), [
        'AudAudioFileLoop(100 to 499, count 0)',
        'AudAudioFileLoop(600 to 899, count 3)',
      ]);
    });

    test('tells the playing time and describes itself', () {
      const info = AudAudioFileInfo(
        path: 'a.wav',
        format: AudAudioFileFormat.wav,
        frames: 66150,
        sampleRate: 44100,
        channels: 2,
        bitsPerSample: 32,
        isFloat: true,
      );
      expect(info.duration, const Duration(milliseconds: 1500));
      expect(info.loops, isEmpty);
      expect(
        '$info',
        'a.wav: wav, 2 channels, 44100 Hz, 32 bit float, 66150 frames',
      );
    });
  });
}
