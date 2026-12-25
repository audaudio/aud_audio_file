// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

// #############################################################################
/// The format of an audio file.
enum AudAudioFileFormat {
  /// FLAC, the lossless codec.
  flac,

  /// WAV with integer or float samples.
  wav,
}

// #############################################################################
/// A loop of a WAV file, as samplers store it in the chunk `smpl`.
class AudAudioFileLoop {
  /// Creates the loop.
  const AudAudioFileLoop({
    required this.start,
    required this.end,
    required this.count,
  });

  /// The first frame of the loop.
  final int start;

  /// The last frame of the loop, which is played too.
  final int end;

  /// How often the loop is played; 0 is for ever.
  final int count;

  @override
  String toString() => 'AudAudioFileLoop($start to $end, count $count)';
}

// #############################################################################
/// What the header of an audio file tells.
class AudAudioFileInfo {
  /// Creates the info.
  const AudAudioFileInfo({
    required this.path,
    required this.format,
    required this.frames,
    required this.sampleRate,
    required this.channels,
    required this.bitsPerSample,
    required this.isFloat,
    this.loops = const [],
  });

  /// The path of the file.
  final String path;

  /// The format, found by the content, not by the name.
  final AudAudioFileFormat format;

  /// The frames per channel.
  final int frames;

  /// The sample rate in Hz.
  final double sampleRate;

  /// The number of channels.
  final int channels;

  /// The bits of a sample in the file.
  final int bitsPerSample;

  /// Whether the file holds float samples instead of integers.
  final bool isFloat;

  /// The loops of a WAV file, 8 at most; empty for FLAC.
  final List<AudAudioFileLoop> loops;

  /// The playing time.
  Duration get duration => Duration(
    microseconds: (frames / sampleRate * Duration.microsecondsPerSecond)
        .round(),
  );

  @override
  String toString() =>
      '$path: ${format.name}, $channels channels, ${sampleRate.round()} Hz, '
      '$bitsPerSample bit${isFloat ? ' float' : ''}, $frames frames';
}
