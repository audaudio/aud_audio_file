// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'dart:io';
import 'dart:math';
import 'dart:typed_data';

import 'package:aud_audio_file/aud_audio_file.dart';
import 'package:test/test.dart';

/// A folder for the files of a test, deleted when the test ends.
Directory createFolder() {
  final folder = Directory.systemTemp.createTempSync('aud_audio_file_');
  addTearDown(() => folder.deleteSync(recursive: true));
  return folder;
}

/// Noise on the grid of [bits], different per channel.
AudAudioData noise({
  int channels = 2,
  int frames = 10000,
  int bits = 24,
  double sampleRate = 48000,
}) {
  final random = Random(channels * 100 + bits);
  final scale = 1 << (bits - 1);
  return AudAudioData(
    channels: [
      for (var c = 0; c < channels; c++)
        Float32List.fromList([
          for (var i = 0; i < frames; i++)
            (random.nextInt(2 * scale) - scale) / scale,
        ]),
    ],
    sampleRate: sampleRate,
  );
}

/// The frames [start] to [end] of [data].
List<Float32List> cut(AudAudioData data, int start, [int? end]) => [
  for (final channel in data.channels) channel.sublist(start, end),
];

/// Matches an [AudFileException] with [code] for [path].
Matcher throwsFileError(int code, String path) => throwsA(
  isA<AudFileException>()
      .having((e) => e.code, 'code', code)
      .having((e) => e.path, 'path', path),
);

/// A WAV file with 24-bit samples and the given loops.
Uint8List wav24(AudAudioData data, {List<AudAudioFileLoop> loops = const []}) {
  final bytes = BytesBuilder();
  void text(String value) => bytes.add(value.codeUnits);
  void int16(int value) => bytes.add([value & 0xFF, (value >> 8) & 0xFF]);
  void int32(int value) {
    int16(value);
    int16(value >> 16);
  }

  final channels = data.channels.length;
  final dataBytes = data.frames * channels * 3;
  final smplBytes = loops.isEmpty ? 0 : 36 + 24 * loops.length;
  text('RIFF');
  int32(36 + dataBytes + (loops.isEmpty ? 0 : 8 + smplBytes));
  text('WAVEfmt ');
  int32(16);
  int16(1);
  int16(channels);
  int32(data.sampleRate.round());
  int32(data.sampleRate.round() * channels * 3);
  int16(channels * 3);
  int16(24);
  text('data');
  int32(dataBytes);
  for (var i = 0; i < data.frames; i++) {
    for (final channel in data.channels) {
      final value = (channel[i] * 0x800000).round();
      int16(value);
      bytes.addByte((value >> 16) & 0xFF);
    }
  }
  if (loops.isNotEmpty) {
    text('smpl');
    int32(smplBytes);
    for (final value in [0, 0, 20833, 60, 0, 0, 0, loops.length, 0]) {
      int32(value);
    }
    for (final (index, loop) in loops.indexed) {
      for (final value in [index, 0, loop.start, loop.end, 0, loop.count]) {
        int32(value);
      }
    }
  }
  return bytes.toBytes();
}
