// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'dart:io';
import 'dart:typed_data';

import 'package:aud_audio_core/aud_audio_core.dart';
import 'package:aud_audio_file/aud_audio_file_ffi.dart';
import 'package:test/test.dart';

import 'test_files.dart';

// The calls of the helper isolates, on the isolate of the test.
void main() {
  late String path;

  setUp(() => path = '${createFolder().path}/sound.flac');

  group('AudAudioFileFfi', () {
    test('writes, tells and reads', () {
      final data = noise(frames: 150000);
      final written = AudAudioFileFfi.writeSync(path, data);
      expect(written.frames, 150000);
      expect(AudAudioFileFfi.infoSync(path).channels, 2);
      expect(AudAudioFileFfi.readSync(path).channels, data.channels);
      expect(
        AudAudioFileFfi.readSync(path, start: 70000, frames: 66000).channels,
        cut(data, 70000, 136000),
      );
    });

    test('dithers when it is asked to', () {
      final data = noise(bits: 16);
      List<Float32List> written({int bits = 24, AudFileDither? dither}) {
        AudAudioFileFfi.writeSync(
          path,
          data,
          bitsPerSample: bits,
          dither: dither,
        );
        return AudAudioFileFfi.readSync(path).channels;
      }

      expect(written(), data.channels);
      expect(written(bits: 16), isNot(data.channels));
      expect(written(bits: 16, dither: AudFileDither.none), data.channels);
    });

    test('reports errors and leaves no file behind', () {
      final data = AudAudioData(
        channels: [Float32List(3), Float32List(4)],
        sampleRate: 48000,
      );
      expect(
        () => AudAudioFileFfi.writeSync(path, data),
        throwsFileError(AUD_ERROR_INVALID_ARGUMENT, path),
      );
      expect(File(path).existsSync(), isFalse);
      expect(
        () => AudAudioFileFfi.infoSync(path),
        throwsFileError(AUD_ERROR_NOT_FOUND, path),
      );
      AudAudioFileFfi.writeSync(path, noise());
      expect(
        () => AudAudioFileFfi.readSync(path, start: -1),
        throwsFileError(AUD_ERROR_INVALID_ARGUMENT, path),
      );
    });

    test('tells the loops of a WAV file', () {
      File(path).writeAsBytesSync(
        wav24(
          noise(frames: 100),
          loops: const [AudAudioFileLoop(start: 10, end: 89, count: 2)],
        ),
      );
      final info = AudAudioFileFfi.infoSync(path);
      expect(info.format, AudAudioFileFormat.wav);
      final [loop] = info.loops;
      expect((loop.start, loop.end, loop.count), (10, 89, 2));
    });
  });
}
