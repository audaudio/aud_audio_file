// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'aud_audio_data.dart';
import 'aud_audio_file_info.dart';
import 'aud_audio_file_stub.dart'
    if (dart.library.ffi) 'aud_audio_file_native.dart'
    as platform;
import 'aud_audio_file_writer.dart';

// #############################################################################
/// Reads FLAC and WAV files and writes FLAC files.
///
/// Every call works on a helper isolate and throws an `AudFileException`
/// when it fails. Samples keep the rate of the file; nothing converts it.
///
/// ```dart
/// final info = await AudAudioFile.info('piano.wav');
/// final second = await AudAudioFile.read(
///   'piano.wav',
///   frames: info.sampleRate.round(),
/// );
/// await AudAudioFile.write('second.flac', second);
/// ```
abstract final class AudAudioFile {
  // ...........................................................................
  /// Tells length, rate, channels and bit depth of the file at [path]
  /// without decoding its audio. Only a FLAC stream that does not state its
  /// length is decoded once to count its frames.
  static Future<AudAudioFileInfo> info(String path) => platform.info(path);

  // ...........................................................................
  /// Reads [frames] frames from frame [start] on; without [frames], up to
  /// the end. A range that reaches behind the end gives the frames that
  /// exist.
  static Future<AudAudioData> read(String path, {int start = 0, int? frames}) =>
      platform.read(path, start: start, frames: frames);

  // ...........................................................................
  /// Reads the same range as [read] in blocks of [blockFrames] frames, the
  /// last one shorter. The next block is read when the listener took the one
  /// before, so a file of any length needs the memory of one block.
  static Stream<AudAudioData> blocks(
    String path, {
    int start = 0,
    int? frames,
    int blockFrames = 65536,
  }) => platform.blocks(
    path,
    start: start,
    frames: frames,
    blockFrames: blockFrames,
  );

  // ...........................................................................
  /// Writes [data] as a FLAC file to [path], replaces a file that is there,
  /// and tells what the file holds.
  ///
  /// - [bitsPerSample] 16 or 24
  /// - [dither] triangular at 16 bit and none at 24 bit when it is null
  /// - [compression] 0, the fastest, to 8, the smallest file
  static Future<AudAudioFileInfo> write(
    String path,
    AudAudioData data, {
    int bitsPerSample = 24,
    AudFileDither? dither,
    int compression = 5,
  }) => platform.write(
    path,
    data,
    bitsPerSample: bitsPerSample,
    dither: dither,
    compression: compression,
  );

  // ...........................................................................
  /// Creates a FLAC file at [path] that is written block by block, with 1 to
  /// 8 [channels] and a whole [sampleRate]; the other arguments are those of
  /// [write]. Throws at once when the file cannot be created.
  static AudAudioFileWriter create(
    String path, {
    required double sampleRate,
    required int channels,
    int bitsPerSample = 24,
    AudFileDither? dither,
    int compression = 5,
  }) => platform.create(
    path,
    sampleRate: sampleRate,
    channels: channels,
    bitsPerSample: bitsPerSample,
    dither: dither,
    compression: compression,
  );
}
