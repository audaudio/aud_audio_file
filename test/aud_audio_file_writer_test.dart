// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'dart:io';
import 'dart:typed_data';

import 'package:aud_audio_core/aud_audio_core.dart';
import 'package:aud_audio_file/aud_audio_file.dart';
import 'package:test/test.dart';

import 'test_files.dart';

void main() {
  late String path;

  setUp(() => path = '${createFolder().path}/take.flac');

  AudAudioFileWriter create() =>
      AudAudioFile.create(path, sampleRate: 44100, channels: 2);

  group('AudAudioFileWriter', () {
    test('writes blocks of any size in the order of the calls', () async {
      final data = noise(frames: 100000);
      final writer = create();
      expect(writer.path, path);
      expect(writer.frames, 0);
      await writer.add(cut(data, 0, 1));
      expect(writer.frames, 1);
      // Not awaited one by one.
      await Future.wait([
        writer.add(cut(data, 1, 70001)),
        writer.add(cut(data, 70001, 70001)),
        writer.add(cut(data, 70001)),
      ]);
      expect(writer.frames, 100000);
      final info = await writer.finish();
      expect(info.frames, 100000);
      expect(info.sampleRate, 44100);
      expect((await AudAudioFile.read(path)).channels, data.channels);
    });

    test('finishes after the blocks that are under way', () async {
      final data = noise();
      final writer = create();
      final added = writer.add(data.channels);
      final info = await writer.finish();
      await added;
      expect(info.frames, 10000);
    });

    test('leaves no file when it is cancelled', () async {
      final writer = create();
      await writer.add(noise().channels);
      expect(File(path).existsSync(), isTrue);
      await writer.cancel();
      expect(File(path).existsSync(), isFalse);
    });

    test('refuses blocks that do not fit and goes on', () async {
      final writer = create();
      for (final block in [
        <Float32List>[],
        [Float32List(5)],
        [Float32List(5), Float32List(6)],
      ]) {
        await expectLater(
          writer.add(block),
          throwsFileError(AUD_ERROR_INVALID_ARGUMENT, path),
        );
      }
      expect(writer.frames, 0);
      await writer.add([Float32List(5), Float32List(5)]);
      expect((await writer.finish()).frames, 5);
    });

    test('takes no call after its end', () async {
      final writer = create();
      await writer.finish();
      expect(() => writer.add([]), throwsStateError);
      expect(writer.finish, throwsStateError);
      expect(writer.cancel, throwsStateError);
      expect(File(path).existsSync(), isTrue);
    });

    test('throws at once when the file cannot be created', () {
      final missing = '$path/no/take.flac';
      expect(
        () => AudAudioFile.create(missing, sampleRate: 48000, channels: 1),
        throwsFileError(AUD_ERROR_NOT_FOUND, missing),
      );
      expect(
        () => AudAudioFile.create(path, sampleRate: 48000, channels: 9),
        throwsFileError(AUD_ERROR_INVALID_ARGUMENT, path),
      );
    });
  });
}
