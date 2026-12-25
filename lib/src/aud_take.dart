// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

// #############################################################################
/// How a take ended.
enum AudTakeStatus {
  /// As it was asked for, every frame in the files.
  complete,

  /// Cancelled; the files are deleted.
  cancelled,

  /// The files were written too slowly: they have their length, and the
  /// frames that were lost are silence.
  overrun,

  /// The stream broke off - an interruption, another device or rate, the end
  /// of the engine. The files hold what came before; those of a recorder
  /// that was only armed are deleted.
  cut,

  /// A file could not be written, e.g. on a full disk.
  failed;

  // ...........................................................................
  /// The status with the [code] a recorder sends.
  static AudTakeStatus fromCode(int code) =>
      code >= 0 && code < values.length ? values[code] : failed;
}

// #############################################################################
/// A bus of an [AudTake].
class AudTakeBus {
  /// Creates the bus.
  const AudTakeBus({
    required this.bus,
    required this.file,
    required this.peak,
    required this.clipped,
  });

  // ...........................................................................
  /// The index of the input bus of the recorder.
  final int bus;

  /// The path of the file.
  final String file;

  /// The largest absolute sample behind the trim, 1 at 0 dBFS. The file
  /// holds nothing above 1.
  final double peak;

  /// The samples at or above the limit, over all channels.
  final int clipped;

  @override
  String toString() => 'AudTakeBus($bus, $file, peak $peak, $clipped clipped)';
}

// #############################################################################
/// A finished take of an `AudTakeRecorder`.
class AudTake {
  /// Creates the take.
  const AudTake({
    required this.start,
    required this.frames,
    required this.status,
    this.droppedFrames = 0,
    this.triggerFrame,
    this.buses = const [],
  });

  // ...........................................................................
  /// The sample position of the engine the first frame of the files belongs
  /// to, the shift taken off: a sound the engine played there is at the
  /// beginning of the files.
  final int start;

  /// The frames of each file. 0 for a take whose recorder went before it
  /// could report; the files tell then.
  final int frames;

  /// How the take ended.
  final AudTakeStatus status;

  /// The frames that are silence because the files were written too slowly.
  final int droppedFrames;

  /// The sample position whose level started the take, on the clock of
  /// [start]: the pre-roll lies between the two. Null for a take by `record`
  /// and when the level never rose.
  final int? triggerFrame;

  /// The buses that were recorded, in the order of their indices; none when
  /// the take was cancelled or its recorder went.
  final List<AudTakeBus> buses;

  /// Whether every frame that was asked for is in the files.
  bool get isComplete => status == AudTakeStatus.complete;

  @override
  String toString() =>
      'AudTake(${status.name}, $frames frames from $start, '
      '$droppedFrames dropped, $buses)';
}
