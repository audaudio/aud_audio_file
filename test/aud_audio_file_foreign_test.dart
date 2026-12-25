// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'dart:io';
import 'dart:math';

import 'package:aud_audio_file/aud_audio_file.dart';
import 'package:test/test.dart';

import 'test_files.dart';

/// The arguments that make a decoder of this machine write [flac] as a WAV
/// file, or null without a decoder.
List<String>? _decoder(String flac, String wav) {
  if (Platform.isMacOS) {
    return ['afconvert', '-f', 'WAVE', '-d', 'LEI24', flac, wav];
  }
  final find = Platform.isWindows ? 'where' : 'which';
  return Process.runSync(find, ['flac']).exitCode == 0
      ? ['flac', '-d', '-f', '-s', '-o', wav, flac]
      : null;
}

void main() {
  group('a foreign codec', () {
    test('decodes what is written here', () async {
      final folder = createFolder().path;
      final command = _decoder('$folder/a.flac', '$folder/a.wav');
      if (command == null) {
        markTestSkipped('No FLAC decoder on this machine; install flac');
        return;
      }
      final data = noise(frames: 100000);
      await AudAudioFile.write('$folder/a.flac', data);
      final result = Process.runSync(command.first, command.sublist(1));
      expect(result.exitCode, 0, reason: '${result.stderr}');
      final decoded = await AudAudioFile.read('$folder/a.wav');
      expect(decoded.channels, data.channels);
    });

    test('wrote a file that is read here', () async {
      // A quarter second of 440 Hz at half of full scale, by afconvert.
      const path = 'test/fixtures/tone_24.flac';
      final info = await AudAudioFile.info(path);
      expect(info.frames, 12000);
      expect(info.bitsPerSample, 24);
      expect(info.channels, 1);
      final [samples] = (await AudAudioFile.read(path)).channels;
      for (final (i, sample) in samples.indexed) {
        final expected = 0.5 * sin(2 * pi * 440 * i / 48000);
        expect(sample, closeTo(expected, 1 / 0x800000));
      }
    });
  });
}
