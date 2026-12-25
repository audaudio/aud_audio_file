// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

/// Reads FLAC and WAV files as float samples and writes FLAC files, off the
/// isolate that asks. Compiles for the web, where every call throws an
/// [UnsupportedError].
library;

export 'src/aud_audio_data.dart';
export 'src/aud_audio_file.dart';
export 'src/aud_audio_file_info.dart';
export 'src/aud_audio_file_version.dart';
export 'src/aud_audio_file_writer.dart';
export 'src/aud_file_exception.dart';
