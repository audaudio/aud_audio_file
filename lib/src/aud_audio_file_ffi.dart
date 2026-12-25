// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'dart:ffi';
import 'dart:math';
import 'dart:typed_data';

import 'package:aud_audio_core/aud_audio_core.dart';
import 'package:ffi/ffi.dart';

import 'aud_audio_data.dart';
import 'aud_audio_file_bindings_generated.dart' as bindings;
import 'aud_audio_file_info.dart';
import 'aud_audio_file_writer.dart';
import 'aud_file_exception.dart';

// #############################################################################
/// The calls of `AudAudioFile` on the isolate that calls: for an app that
/// reads many files on an isolate of its own. On the isolate of the UI they
/// block it.
abstract final class AudAudioFileFfi {
  /// See `AudAudioFile.info`.
  static AudAudioFileInfo infoSync(String path) {
    final reader = AudFileReaderFfi.open(path);
    try {
      return reader.info;
    } finally {
      reader.close();
    }
  }

  /// See `AudAudioFile.read`.
  static AudAudioData readSync(String path, {int start = 0, int? frames}) {
    final reader = AudFileReaderFfi.open(path);
    try {
      return reader.read(start, frames ?? reader.info.frames);
    } finally {
      reader.close();
    }
  }

  /// See `AudAudioFile.write`.
  static AudAudioFileInfo writeSync(
    String path,
    AudAudioData data, {
    int bitsPerSample = 24,
    AudFileDither? dither,
    int compression = 5,
  }) {
    final writer = AudFileWriterFfi.create(
      path,
      sampleRate: data.sampleRate,
      channels: data.channels.length,
      bitsPerSample: bitsPerSample,
      dither: dither,
      compression: compression,
    );
    try {
      writer.add(data.channels);
    } catch (_) {
      writer.abort();
      rethrow;
    }
    return writer.finish();
  }
}

/// The frames that cross the border to native memory at once.
const int _chunkFrames = 65536;

/// From this many frames on, a range proves its last frame before memory is
/// allocated for it: a damaged header may claim any length.
const int _provenFrames = 1 << 24;

// #############################################################################
/// An open reader of the native library. It holds an address and plain
/// values only, so it can be sent to another isolate; one isolate uses it at
/// a time.
class AudFileReaderFfi {
  AudFileReaderFfi._(this._address, this.info);

  /// Opens the file at [path].
  factory AudFileReaderFfi.open(String path) => using((arena) {
    final result = arena<Int32>();
    final reader = bindings.aud_file_reader_open(
      path.toNativeUtf8(allocator: arena).cast(),
      result,
    );
    AudFileException.check(result.value, 'open', path);
    final info = arena<bindings.AudFileInfo>();
    info.ref.struct_size = sizeOf<bindings.AudFileInfo>();
    bindings.aud_file_reader_info(reader, info);
    return AudFileReaderFfi._(reader.address, _infoOf(path, info.ref));
  });

  // ...........................................................................
  /// Reads up to [frames] frames from frame [start] on.
  AudAudioData read(int start, int frames) {
    if (start < 0 || frames < 0) {
      AudFileException.check(AUD_ERROR_INVALID_ARGUMENT, 'read', info.path);
    }
    final count = min(frames, max(0, info.frames - start));
    if (count >= _provenFrames) read(start + count - 1, 1);
    final channels = [
      for (var c = 0; c < info.channels; c++) Float32List(count),
    ];
    using((arena) {
      final chunk = min(count, _chunkFrames);
      final buffers = _allocate(arena, info.channels, chunk);
      for (var done = 0; done < count; done += chunk) {
        final block = min(chunk, count - done);
        AudFileException.check(
          bindings.aud_file_reader_read(_pointer, start + done, block, buffers),
          'read',
          info.path,
        );
        for (final (c, channel) in channels.indexed) {
          channel.setAll(done, buffers[c].asTypedList(block));
        }
      }
    });
    return AudAudioData(channels: channels, sampleRate: info.sampleRate);
  }

  // ...........................................................................
  /// Closes the file.
  void close() => bindings.aud_file_reader_close(_pointer);

  /// What the file holds.
  final AudAudioFileInfo info;

  final int _address;
  Pointer<bindings.AudFileReader> get _pointer => Pointer.fromAddress(_address);

  static AudAudioFileInfo _infoOf(String path, bindings.AudFileInfo info) =>
      AudAudioFileInfo(
        path: path,
        format: info.format == bindings.AUD_FILE_FORMAT_FLAC
            ? AudAudioFileFormat.flac
            : AudAudioFileFormat.wav,
        frames: info.frames,
        sampleRate: info.sample_rate,
        channels: info.channels,
        bitsPerSample: info.bits_per_sample,
        isFloat: info.is_float != 0,
        loops: [
          for (var i = 0; i < info.num_loops; i++)
            AudAudioFileLoop(
              start: info.loops[i].start,
              end: info.loops[i].end,
              count: info.loops[i].count,
            ),
        ],
      );
}

// #############################################################################
/// An open writer of the native library. Like [AudFileReaderFfi], it can be
/// sent to another isolate. [finish] and [abort] end it.
class AudFileWriterFfi {
  AudFileWriterFfi._(this._address, this.path, this.channels);

  /// Creates the file at [path]; see `AudAudioFile.create`.
  factory AudFileWriterFfi.create(
    String path, {
    required double sampleRate,
    required int channels,
    int bitsPerSample = 24,
    AudFileDither? dither,
    int compression = 5,
  }) => using((arena) {
    final triangular = dither == null
        ? bitsPerSample == 16
        : dither == AudFileDither.triangular;
    final config = arena<bindings.AudFileWriterConfig>();
    config.ref
      ..struct_size = sizeOf<bindings.AudFileWriterConfig>()
      ..channels = channels
      ..sample_rate = sampleRate
      ..bits_per_sample = bitsPerSample
      ..dither = triangular
          ? bindings.AUD_FILE_DITHER_TRIANGULAR
          : bindings.AUD_FILE_DITHER_NONE
      ..compression = compression;
    final result = arena<Int32>();
    final writer = bindings.aud_file_writer_create(
      path.toNativeUtf8(allocator: arena).cast(),
      config,
      result,
    );
    AudFileException.check(result.value, 'create', path);
    return AudFileWriterFfi._(writer.address, path, channels);
  });

  // ...........................................................................
  /// Appends one list of samples per channel, all of the same length.
  void add(List<Float32List> samples) {
    final count = samples.isEmpty ? 0 : samples.first.length;
    if (samples.length != channels ||
        samples.any((channel) => channel.length != count)) {
      AudFileException.check(AUD_ERROR_INVALID_ARGUMENT, 'write', path);
    }
    using((arena) {
      final chunk = min(count, _chunkFrames);
      final buffers = _allocate(arena, channels, chunk);
      for (var done = 0; done < count; done += chunk) {
        final block = min(chunk, count - done);
        for (final (c, channel) in samples.indexed) {
          buffers[c].asTypedList(block).setRange(0, block, channel, done);
        }
        AudFileException.check(
          bindings.aud_file_writer_write(_pointer, buffers, block),
          'write',
          path,
        );
      }
    });
  }

  // ...........................................................................
  /// Completes and closes the file and tells what it holds.
  AudAudioFileInfo finish() {
    AudFileException.check(
      bindings.aud_file_writer_finish(_pointer, nullptr),
      'finish',
      path,
    );
    return AudAudioFileFfi.infoSync(path);
  }

  /// Closes the file and deletes it.
  void abort() => bindings.aud_file_writer_abort(_pointer);

  /// The path of the file.
  final String path;

  /// The number of channels.
  final int channels;

  final int _address;
  Pointer<bindings.AudFileWriter> get _pointer => Pointer.fromAddress(_address);
}

// .............................................................................
/// One buffer of [frames] frames per channel.
Pointer<Pointer<Float>> _allocate(Arena arena, int channels, int frames) {
  final buffers = arena<Pointer<Float>>(max(1, channels));
  for (var c = 0; c < channels; c++) {
    buffers[c] = arena<Float>(max(1, frames));
  }
  return buffers;
}
