// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'dart:ffi';

import 'package:aud_audio_core/aud_audio_core.dart';
import 'package:aud_audio_core/aud_audio_core_bindings.dart' as core;
import 'package:aud_audio_file/aud_audio_file_ffi.dart';
import 'package:aud_audio_graph/aud_audio_graph_ffi.dart';
import 'package:test/test.dart';

import 'test_files.dart';

void main() {
  group('AudAudioFilePackage', () {
    late AudGraphFfi graph;

    setUp(() => graph = AudGraphFfi(listen: false, maxFrames: 256));
    tearDown(() => graph.dispose());

    test('register is the function an engine calls', () {
      expect(AudAudioFilePackage.name, 'aud_audio_file');
      final register = AudAudioFilePackage.register
          .asFunction<int Function(Pointer<core.AudHostApi>)>();
      expect(register(graph.hostApi), AUD_OK);
      expect(graph.nodeType(AudFileRecorder.typeId), isNotNull);
      expect(register(nullptr), AUD_ERROR_INVALID_ARGUMENT);
    });

    test('registerWith() throws what the engine refuses', () {
      AudAudioFilePackage.registerWith(graph.hostApi);
      expect(
        () => AudAudioFilePackage.registerWith(graph.hostApi),
        throwsFileError(AUD_ERROR_DUPLICATE_TYPE, ''),
      );
    });
  });
}
