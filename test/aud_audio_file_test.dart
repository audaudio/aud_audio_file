// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'dart:async';
import 'dart:io';
import 'dart:typed_data';

import 'package:aud_audio_core/aud_audio_core.dart';
import 'package:aud_audio_file/aud_audio_file.dart';
import 'package:aud_audio_graph/aud_audio_graph_ffi.dart';
import 'package:test/test.dart';

import 'test_files.dart';

void main() {
  late String folder;
  late String path;

  setUp(() {
    folder = createFolder().path;
    path = '$folder/sound.flac';
  });

  group('AudAudioFile', () {
    group('write and read', () {
      for (final bits in [16, 24]) {
        test('give the same samples at $bits bit', () async {
          final data = noise(bits: bits, frames: 150000);
          final info = await AudAudioFile.write(
            path,
            data,
            bitsPerSample: bits,
            dither: AudFileDither.none,
          );
          expect(info.path, path);
          expect(info.format, AudAudioFileFormat.flac);
          expect(info.frames, 150000);
          expect(info.sampleRate, 48000);
          expect(info.channels, 2);
          expect(info.bitsPerSample, bits);
          expect(info.isFloat, isFalse);

          final read = await AudAudioFile.read(path);
          expect(read.channels, data.channels);
          expect(read.sampleRate, 48000);
          expect(read.frames, 150000);
        });
      }

      test('dither at 16 bit only, when nothing else is asked', () async {
        final data = noise(bits: 16);
        await AudAudioFile.write(path, data, bitsPerSample: 16);
        expect((await AudAudioFile.read(path)).channels, isNot(data.channels));
        await AudAudioFile.write(path, data);
        expect((await AudAudioFile.read(path)).channels, data.channels);
        await AudAudioFile.write(path, data, dither: AudFileDither.triangular);
        expect((await AudAudioFile.read(path)).channels, isNot(data.channels));
      });

      test('compress more at a higher level', () async {
        // A ramp, which a predictor finds.
        final data = AudAudioData(
          channels: [
            Float32List.fromList([
              for (var i = 0; i < 48000; i++) (i % 1000) * (i % 77) / 77000,
            ]),
          ],
          sampleRate: 48000,
        );
        await AudAudioFile.write(path, data, compression: 0);
        final fast = File(path).lengthSync();
        await AudAudioFile.write(path, data, compression: 8);
        expect(File(path).lengthSync(), lessThan(fast));
      });

      test('take what a file with no frames holds', () async {
        final info = await AudAudioFile.write(
          path,
          AudAudioData(channels: [Float32List(0)], sampleRate: 44100),
        );
        expect(info.frames, 0);
        expect((await AudAudioFile.read(path)).channels, [Float32List(0)]);
      });

      test('report blocks that do not fit and leave no file', () async {
        await expectLater(
          AudAudioFile.write(
            path,
            AudAudioData(
              channels: [Float32List(3), Float32List(4)],
              sampleRate: 48000,
            ),
          ),
          throwsFileError(AUD_ERROR_INVALID_ARGUMENT, path),
        );
        expect(File(path).existsSync(), isFalse);
      });

      test('report arguments out of range', () async {
        for (final write in [
          () => AudAudioFile.write(path, noise(), bitsPerSample: 20),
          () => AudAudioFile.write(path, noise(), compression: 9),
          () => AudAudioFile.write(path, noise(sampleRate: 0.5)),
          () => AudAudioFile.write(
            path,
            const AudAudioData(channels: [], sampleRate: 48000),
          ),
        ]) {
          await expectLater(
            write(),
            throwsFileError(AUD_ERROR_INVALID_ARGUMENT, path),
          );
        }
        final missing = '$folder/no/folder.flac';
        await expectLater(
          AudAudioFile.write(missing, noise()),
          throwsFileError(AUD_ERROR_NOT_FOUND, missing),
        );
      });
    });

    group('read', () {
      test('gives a range', () async {
        final data = noise();
        await AudAudioFile.write(path, data);
        final range = await AudAudioFile.read(path, start: 4000, frames: 5000);
        expect(range.channels, cut(data, 4000, 9000));
        final rest = await AudAudioFile.read(path, start: 9500);
        expect(rest.channels, cut(data, 9500));
        final short = await AudAudioFile.read(path, start: 9990, frames: 100);
        expect(short.channels, cut(data, 9990));
        final behind = await AudAudioFile.read(path, start: 20000);
        expect(behind.frames, 0);
        expect(behind.channels, hasLength(2));
      });

      test('reads a WAV with 24 bit, which the graph refuses', () async {
        final data = noise();
        final wav = '$folder/sound.wav';
        File(wav).writeAsBytesSync(wav24(data));
        expect(() => AudWavFile.read(wav), throwsA(anything));
        expect((await AudAudioFile.read(wav)).channels, data.channels);
      });

      test('reports a file that is cut off', () async {
        await AudAudioFile.write(path, noise(frames: 50000));
        final bytes = File(path).readAsBytesSync();
        File(path).writeAsBytesSync(bytes.sublist(0, bytes.length ~/ 2));
        expect((await AudAudioFile.info(path)).frames, 50000);
        await expectLater(
          AudAudioFile.read(path),
          throwsFileError(AUD_ERROR_FORMAT, path),
        );
      });

      test('reports a file that is not there', () async {
        await expectLater(
          AudAudioFile.read(path),
          throwsFileError(AUD_ERROR_NOT_FOUND, path),
        );
        await expectLater(
          AudAudioFile.info(path),
          throwsFileError(AUD_ERROR_NOT_FOUND, path),
        );
      });

      test('reports a negative range', () async {
        await AudAudioFile.write(path, noise());
        for (final read in [
          () => AudAudioFile.read(path, start: -1),
          () => AudAudioFile.read(path, frames: -1),
        ]) {
          await expectLater(
            read(),
            throwsFileError(AUD_ERROR_INVALID_ARGUMENT, path),
          );
        }
      });
    });

    group('blocks', () {
      test('gives the file in blocks', () async {
        final data = noise();
        await AudAudioFile.write(path, data);
        final blocks = await AudAudioFile.blocks(
          path,
          blockFrames: 3000,
        ).toList();
        expect([for (final b in blocks) b.frames], [3000, 3000, 3000, 1000]);
        for (final (i, block) in blocks.indexed) {
          expect(block.channels, cut(data, i * 3000, i * 3000 + block.frames));
          expect(block.sampleRate, 48000);
        }
      });

      test('gives a range in blocks', () async {
        final data = noise();
        await AudAudioFile.write(path, data);
        Future<List<int>> lengths({int start = 0, int? frames}) =>
            AudAudioFile.blocks(
              path,
              start: start,
              frames: frames,
              blockFrames: 400,
            ).map((block) => block.frames).toList();
        expect(await lengths(start: 100, frames: 1000), [400, 400, 200]);
        expect(await lengths(start: 9500, frames: 1000), [400, 100]);
        expect(await lengths(start: 9500), [400, 100]);
        expect(await lengths(start: 10001), isEmpty);
        expect(await lengths(frames: 0), isEmpty);
      });

      test('reads no further while the listener pauses', () async {
        // The file is cut off in its second half, so reading on would fail.
        await AudAudioFile.write(path, noise(frames: 50000));
        final bytes = File(path).readAsBytesSync();
        File(path).writeAsBytesSync(bytes.sublist(0, bytes.length ~/ 2));
        final first = Completer<void>();
        final failed = Completer<Object>();
        var blocks = 0;
        late final StreamSubscription<AudAudioData> subscription;
        subscription = AudAudioFile.blocks(path, blockFrames: 20000).listen((
          _,
        ) {
          blocks++;
          subscription.pause();
          first.complete();
        }, onError: failed.complete);
        await first.future;
        await Future<void>.delayed(const Duration(milliseconds: 100));
        expect(blocks, 1);
        expect(failed.isCompleted, isFalse);
        subscription.resume();
        expect(
          await failed.future,
          isA<AudFileException>().having(
            (e) => e.code,
            'code',
            AUD_ERROR_FORMAT,
          ),
        );
        await subscription.cancel();
      });

      test('ends when the listener has enough', () async {
        final data = noise();
        await AudAudioFile.write(path, data);
        final first = await AudAudioFile.blocks(path, blockFrames: 10).first;
        expect(first.channels, cut(data, 0, 10));
        // The file is closed: Windows deletes no open file.
        File(path).deleteSync();
      });

      test('reports wrong arguments and missing files', () async {
        for (final blocks in [
          AudAudioFile.blocks(path, start: -1),
          AudAudioFile.blocks(path, frames: -1),
          AudAudioFile.blocks(path, blockFrames: 0),
        ]) {
          await expectLater(
            blocks.toList(),
            throwsFileError(AUD_ERROR_INVALID_ARGUMENT, path),
          );
        }
        await expectLater(
          AudAudioFile.blocks(path).toList(),
          throwsFileError(AUD_ERROR_NOT_FOUND, path),
        );
      });
    });

    group('create', () {
      test('gives a writer with the arguments of the caller', () async {
        final data = noise(channels: 3, bits: 16, frames: 500);
        final writer = AudAudioFile.create(
          path,
          sampleRate: 22050,
          channels: 3,
          bitsPerSample: 16,
          dither: AudFileDither.none,
          compression: 8,
        );
        await writer.add(data.channels);
        final info = await writer.finish();
        expect(info.sampleRate, 22050);
        expect(info.channels, 3);
        expect(info.bitsPerSample, 16);
        expect((await AudAudioFile.read(path)).channels, data.channels);
      });
    });
  });
}
