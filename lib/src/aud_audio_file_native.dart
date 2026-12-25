// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'dart:isolate';
import 'dart:math';
import 'dart:typed_data';

import 'package:aud_audio_core/aud_audio_core.dart';

import 'aud_audio_data.dart';
import 'aud_audio_file_ffi.dart';
import 'aud_audio_file_info.dart';
import 'aud_audio_file_writer.dart';
import 'aud_file_exception.dart';

// `AudAudioFile` on native platforms: each call runs one synchronous call of
// aud_audio_file_ffi.dart on a helper isolate, whose result is handed over
// without a copy.

/// See `AudAudioFile.info`.
Future<AudAudioFileInfo> info(String path) =>
    Isolate.run(() => AudAudioFileFfi.infoSync(path));

/// See `AudAudioFile.read`.
Future<AudAudioData> read(String path, {int start = 0, int? frames}) =>
    Isolate.run(
      () => AudAudioFileFfi.readSync(path, start: start, frames: frames),
    );

/// See `AudAudioFile.write`.
Future<AudAudioFileInfo> write(
  String path,
  AudAudioData data, {
  int bitsPerSample = 24,
  AudFileDither? dither,
  int compression = 5,
}) => Isolate.run(
  () => AudAudioFileFfi.writeSync(
    path,
    data,
    bitsPerSample: bitsPerSample,
    dither: dither,
    compression: compression,
  ),
);

// .............................................................................
/// See `AudAudioFile.blocks`.
Stream<AudAudioData> blocks(
  String path, {
  int start = 0,
  int? frames,
  int blockFrames = 65536,
}) async* {
  if (start < 0 || (frames ?? 0) < 0 || blockFrames < 1) {
    AudFileException.check(AUD_ERROR_INVALID_ARGUMENT, 'read', path);
  }
  final reader = await Isolate.run(() => AudFileReaderFfi.open(path));
  try {
    final total = reader.info.frames;
    final int count = min(frames ?? total, max(0, total - start));
    final end = start + count;
    for (var position = start; position < end; position += blockFrames) {
      yield await _readBlock(
        reader,
        position,
        min(blockFrames, end - position),
      );
    }
  } finally {
    reader.close();
  }
}

// The closure for the helper isolate must hold nothing but its arguments.
Future<AudAudioData> _readBlock(AudFileReaderFfi reader, int start, int n) =>
    Isolate.run(() => reader.read(start, n));

// .............................................................................
/// See `AudAudioFile.create`.
AudAudioFileWriter create(
  String path, {
  required double sampleRate,
  required int channels,
  int bitsPerSample = 24,
  AudFileDither? dither,
  int compression = 5,
}) => _Writer(
  AudFileWriterFfi.create(
    path,
    sampleRate: sampleRate,
    channels: channels,
    bitsPerSample: bitsPerSample,
    dither: dither,
    compression: compression,
  ),
);

// #############################################################################
class _Writer implements AudAudioFileWriter {
  _Writer(this._writer);

  @override
  String get path => _writer.path;

  @override
  int get frames => _frames;

  // ...........................................................................
  @override
  Future<void> add(List<Float32List> channels) {
    _checkOpen();
    return _enqueue(() async {
      await _add(_writer, channels);
      _frames += channels.first.length;
    });
  }

  @override
  Future<AudAudioFileInfo> finish() {
    _checkOpen();
    _isClosed = true;
    return _enqueue(() => _finish(_writer));
  }

  @override
  Future<void> cancel() {
    _checkOpen();
    _isClosed = true;
    return _enqueue(() => _abort(_writer));
  }

  // ...........................................................................
  final AudFileWriterFfi _writer;
  int _frames = 0;
  bool _isClosed = false;

  // Completes when the calls so far are done, failed or not.
  Future<void> _last = Future.value();

  void _checkOpen() {
    if (_isClosed) throw StateError('The writer of $path is closed');
  }

  // The native writer takes one call at a time.
  Future<T> _enqueue<T>(Future<T> Function() call) {
    final result = _last.then((_) => call());
    _last = result.then((_) {}, onError: (_) {});
    return result;
  }

  // The closures for the helper isolate must hold nothing but the arguments
  // of these.
  static Future<void> _add(AudFileWriterFfi writer, List<Float32List> block) =>
      Isolate.run(() => writer.add(block));

  static Future<AudAudioFileInfo> _finish(AudFileWriterFfi writer) =>
      Isolate.run(writer.finish);

  static Future<void> _abort(AudFileWriterFfi writer) =>
      Isolate.run(writer.abort);
}
