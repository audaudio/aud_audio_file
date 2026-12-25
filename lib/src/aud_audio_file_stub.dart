// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'aud_audio_data.dart';
import 'aud_audio_file_info.dart';
import 'aud_audio_file_writer.dart';

// `AudAudioFile` where the native library is not available.

Never _unsupported() =>
    throw UnsupportedError('Audio files need a native platform');

/// See `AudAudioFile.info`.
Future<AudAudioFileInfo> info(String path) => _unsupported();

/// See `AudAudioFile.read`.
Future<AudAudioData> read(String path, {int start = 0, int? frames}) =>
    _unsupported();

/// See `AudAudioFile.blocks`.
Stream<AudAudioData> blocks(
  String path, {
  int start = 0,
  int? frames,
  int blockFrames = 65536,
}) => _unsupported();

/// See `AudAudioFile.write`.
Future<AudAudioFileInfo> write(
  String path,
  AudAudioData data, {
  int bitsPerSample = 24,
  AudFileDither? dither,
  int compression = 5,
}) => _unsupported();

/// See `AudAudioFile.create`.
AudAudioFileWriter create(
  String path, {
  required double sampleRate,
  required int channels,
  int bitsPerSample = 24,
  AudFileDither? dither,
  int compression = 5,
}) => _unsupported();
