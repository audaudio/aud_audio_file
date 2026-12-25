// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'aud_audio_file_ffi.dart';
import 'aud_file_bench_result.dart';

// #############################################################################
/// Measures how fast this device decodes a file, on the isolate that calls.
///
/// ```dart
/// print(AudFileBench.decode('piano.flac'));
/// // piano.flac: 1200 times real time, mean 8300 µs, max 9100 µs
/// ```
abstract final class AudFileBench {
  /// Reads the file at [path] once to warm up and then [runs] times, each
  /// time from opening it to the last sample in Dart.
  static AudFileBenchResult decode(String path, {int runs = 20}) {
    final info = AudAudioFileFfi.infoSync(path);
    AudAudioFileFfi.readSync(path);
    final watch = Stopwatch();
    var sum = Duration.zero;
    var max = Duration.zero;
    for (var i = 0; i < runs; i++) {
      watch
        ..reset()
        ..start();
      AudAudioFileFfi.readSync(path);
      final elapsed = watch.elapsed;
      sum += elapsed;
      if (elapsed > max) max = elapsed;
    }
    return AudFileBenchResult(
      path: path,
      duration: info.duration,
      runs: runs,
      mean: sum ~/ runs,
      max: max,
    );
  }
}
