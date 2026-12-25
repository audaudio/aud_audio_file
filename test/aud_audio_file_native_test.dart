// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'package:aud_audio_core/aud_audio_core.dart';
import 'package:aud_audio_file/aud_audio_file.dart';
import 'package:aud_audio_file/src/aud_audio_file_native.dart' as native;
import 'package:test/test.dart';

import 'test_files.dart';

// The behaviour is tested through `AudAudioFile` in aud_audio_file_test.dart;
// here, that every function hands its arguments on.
void main() {
  group('aud_audio_file_native.dart', () {
    test('writes, tells and reads', () async {
      final path = '${createFolder().path}/sound.flac';
      final data = noise(frames: 1000);
      final written = await native.write(path, data, bitsPerSample: 24);
      expect(written.frames, 1000);
      expect((await native.info(path)).bitsPerSample, 24);
      final part = await native.read(path, start: 100, frames: 50);
      expect(part.channels, cut(data, 100, 150));
      final blocks = await native
          .blocks(path, start: 100, frames: 50, blockFrames: 30)
          .toList();
      expect([for (final block in blocks) block.frames], [30, 20]);
    });

    test('creates a file with the given format', () async {
      final path = '${createFolder().path}/take.flac';
      final writer = native.create(
        path,
        sampleRate: 96000,
        channels: 2,
        bitsPerSample: 16,
        dither: AudFileDither.none,
        compression: 0,
      );
      final data = noise(bits: 16, frames: 1000);
      await writer.add(data.channels);
      final info = await writer.finish();
      expect(info.sampleRate, 96000);
      expect(info.bitsPerSample, 16);
      expect((await native.read(path)).channels, data.channels);
    });

    test('refuses blocks of no frames', () {
      expect(
        native.blocks('a.flac', blockFrames: 0).toList(),
        throwsFileError(AUD_ERROR_INVALID_ARGUMENT, 'a.flac'),
      );
    });

    test('creates a writer that counts, is cancelled and is closed', () async {
      final path = '${createFolder().path}/take.flac';
      final writer = native.create(path, sampleRate: 48000, channels: 2);
      expect(writer.path, path);
      await writer.add(noise(frames: 10).channels);
      expect(writer.frames, 10);
      await writer.cancel();
      expect(writer.finish, throwsStateError);
    });
  });
}
