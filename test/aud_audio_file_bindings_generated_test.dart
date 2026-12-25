// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'dart:ffi';

import 'package:aud_audio_file/src/aud_audio_file_bindings_generated.dart';
import 'package:ffi/ffi.dart';
import 'package:test/test.dart';

void main() {
  group('aud_audio_file_bindings_generated.dart', () {
    test('has the layout of the native structs', () {
      // Three uint32_t in the header.
      expect(sizeOf<AudFileLoop>(), 12);
      using((arena) {
        final result = arena<Int32>();
        final reader = aud_file_reader_open(
          'test/fixtures/tone_24.flac'.toNativeUtf8(allocator: arena).cast(),
          result,
        );
        expect(result.value, 0);
        final info = arena<AudFileInfo>();
        info.ref.struct_size = sizeOf<AudFileInfo>();
        expect(aud_file_reader_info(reader, info), 0);
        expect(info.ref.format, AUD_FILE_FORMAT_FLAC);
        expect(info.ref.sample_rate, 48000);
        expect(info.ref.num_loops, 0);
        aud_file_reader_close(reader);
      });
    });
  });
}
