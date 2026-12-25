// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'dart:typed_data';

import 'aud_audio_file_info.dart';

// #############################################################################
/// The noise the writer adds before it rounds samples to the bits of a file.
enum AudFileDither {
  /// Plain rounding: samples that lie on the grid of the file stay the same.
  none,

  /// Triangular noise, two steps of the bit depth wide: the rounding error
  /// becomes an even noise instead of a distortion of quiet sounds.
  triangular,
}

// #############################################################################
/// Writes a FLAC file block by block; `AudAudioFile.create` gives one.
///
/// End it with [finish] or [cancel]: until then the file is open and its
/// header does not know its length.
abstract interface class AudAudioFileWriter {
  /// The path of the file.
  String get path;

  /// The frames written so far.
  int get frames;

  /// Appends a block: one list per channel, all of the same length, which
  /// must not change until the future completes. Blocks are written in the
  /// order of the calls, whether or not each call is awaited.
  Future<void> add(List<Float32List> channels);

  /// Completes the file and tells what it holds. When that fails, the file
  /// stays with what could be written.
  Future<AudAudioFileInfo> finish();

  /// Closes the file and deletes it.
  Future<void> cancel();
}
