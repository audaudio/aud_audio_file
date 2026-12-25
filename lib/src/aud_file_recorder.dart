// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'package:aud_audio_core/aud_audio_core.dart';

// #############################################################################
/// The recorder as the node `aud.file.recorder`: writes up to [maxBuses]
/// input buses `in0` to `in7` of one to eight channels into one FLAC file
/// each, 24 bit at the rate of the engine, all from the same frame to the
/// same frame. It has no output. `AudTakeRecorder` drives it; the messages
/// it takes are in `src/aud_audio_file.h`.
///
/// ```dart
/// final recorder = graph.createNode(
///   AudFileRecorder.typeId,
///   inputChannels: const [1, 2, 2, 2, 2, 2, 2, 2],
/// );
/// graph.transaction((tx) => tx.connect(graph.io, recorder));
/// ```
abstract final class AudFileRecorder {
  // ...........................................................................
  /// The type id of the node.
  static const String typeId = 'aud.file.recorder';

  /// The version of the node type; 2 takes the message `/arm`.
  static const int version = 2;

  /// The input buses of the node, all optional.
  static const int maxBuses = 8;

  // ...........................................................................
  // Parameters

  /// The gain of [bus] in dB, 0 to 60; default 0. It is in front of the
  /// file, the peak and the count of clipped samples.
  static String trim(int bus) {
    RangeError.checkValueInInterval(bus, 0, maxBuses - 1, 'bus');
    return params[bus];
  }

  /// The level in dBFS, -20 to 0, from which on a sample counts as clipped;
  /// default 0. A take keeps the limit it started with.
  static const String limit = 'limit';

  /// The parameter ids in the order of their indices.
  static const List<String> params = [
    'trim0',
    'trim1',
    'trim2',
    'trim3',
    'trim4',
    'trim5',
    'trim6',
    'trim7',
    limit,
  ];

  /// The parameters as the node declares them, in the order of their
  /// indices: ranges, defaults and flags.
  static final List<AudParamDescriptor> paramDescriptors = [
    for (var bus = 0; bus < maxBuses; bus++)
      AudParamDescriptor(
        id: trim(bus),
        name: 'Trim ${bus + 1}',
        unit: 'dB',
        min: 0,
        max: 60,
        defaultValue: 0,
        ramped: true,
      ),
    const AudParamDescriptor(
      id: limit,
      name: 'Limit',
      unit: 'dB',
      min: -20,
      max: 0,
      defaultValue: 0,
      automatable: false,
    ),
  ];

  // ...........................................................................
  /// The string setting with the files of the next take, one path per line
  /// and bus; `AudTakeRecorder` sets it.
  static const String files = 'files';
}
