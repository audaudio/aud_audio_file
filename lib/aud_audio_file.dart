// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

/// Reads FLAC and WAV files as float samples and writes FLAC files, off the
/// isolate that asks, and records takes of a graph with [AudTakeRecorder].
/// Compiles for the web, where every call on a file throws an
/// [UnsupportedError] and no graph has the node of the recorder.
library;

export 'src/aud_audio_data.dart';
export 'src/aud_audio_file.dart';
export 'src/aud_audio_file_info.dart';
export 'src/aud_audio_file_version.dart';
export 'src/aud_audio_file_writer.dart';
export 'src/aud_file_exception.dart';
export 'src/aud_file_recorder.dart';
export 'src/aud_take.dart';
export 'src/aud_take_recorder.dart';
