// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'dart:typed_data';

// #############################################################################
/// Float samples at a sample rate: a whole file, a part of it or what is to
/// be written.
class AudAudioData {
  /// Creates the data.
  const AudAudioData({required this.channels, required this.sampleRate});

  /// One list of samples per channel, all of the same length. Full scale is
  /// -1 to 1.
  final List<Float32List> channels;

  /// The sample rate in Hz.
  final double sampleRate;

  /// The frames per channel.
  int get frames => channels.isEmpty ? 0 : channels.first.length;
}
