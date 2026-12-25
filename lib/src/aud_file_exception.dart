// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'package:aud_audio_core/aud_audio_core.dart';

// #############################################################################
/// Thrown when a file cannot be read or written.
class AudFileException implements Exception {
  /// Creates the exception for a result [code], a [message] and the [path]
  /// of the file.
  const AudFileException(this.code, this.message, this.path);

  /// The result code, one of the `AUD_ERROR_*` constants of
  /// `aud_audio_core`:
  ///
  /// - `AUD_ERROR_NOT_FOUND`: there is no such file, or no such folder
  /// - `AUD_ERROR_FORMAT`: the file is no FLAC or WAV file, or it is damaged
  ///   or cut off where it is read
  /// - `AUD_ERROR_UNSUPPORTED`: a WAV file of a kind that is not read
  /// - `AUD_ERROR_INVALID_ARGUMENT`: an argument is out of range
  /// - `AUD_ERROR_FAILED`: the system refused, e.g. on a full disk
  final int code;

  /// What failed and why.
  final String message;

  /// The path of the file.
  final String path;

  /// The name of the result code, e.g. `AUD_ERROR_FORMAT`.
  String get name => AudAbi.resultName(code);

  /// Returns [result] when it is no error code, otherwise throws the
  /// exception for it: "Could not [what] [path]".
  static int check(int result, String what, String path) {
    if (result < 0) {
      throw AudFileException(
        result,
        'Could not $what $path: ${AudAbi.resultName(result)}',
        path,
      );
    }
    return result;
  }

  @override
  String toString() => 'AudFileException: $message';
}
