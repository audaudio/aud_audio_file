// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

// #############################################################################
/// The speed of the decoder as `AudFileBench.decode` measured it.
class AudFileBenchResult {
  /// Creates a result.
  const AudFileBenchResult({
    required this.path,
    required this.duration,
    required this.runs,
    required this.mean,
    required this.max,
  });

  /// The path of the file.
  final String path;

  /// The playing time of the file.
  final Duration duration;

  /// How often the file was decoded.
  final int runs;

  /// The mean time of a run: open, decode, close.
  final Duration mean;

  /// The longest run.
  final Duration max;

  /// How many times faster than real time the file is decoded on one thread.
  double get realTimeFactor => duration.inMicroseconds / mean.inMicroseconds;

  // ...........................................................................
  /// The result as JSON, e.g. for the report of an integration test.
  Map<String, Object> toJson() => {
    'path': path,
    'durationUs': duration.inMicroseconds,
    'runs': runs,
    'meanUs': mean.inMicroseconds,
    'maxUs': max.inMicroseconds,
    'realTimeFactor': realTimeFactor,
  };

  @override
  String toString() =>
      '$path: ${realTimeFactor.round()} times real time, mean '
      '${mean.inMicroseconds} µs, max ${max.inMicroseconds} µs';
}
