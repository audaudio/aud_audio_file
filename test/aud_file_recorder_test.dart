// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'package:aud_audio_file/aud_audio_file_ffi.dart';
import 'package:aud_audio_graph/aud_audio_graph_ffi.dart';
import 'package:test/test.dart';

void main() {
  group('AudFileRecorder', () {
    test('mirrors the node', () {
      final graph = AudGraphFfi(listen: false, maxFrames: 256);
      addTearDown(graph.dispose);
      AudAudioFilePackage.registerWith(graph.hostApi);
      final node = graph.nodeType(AudFileRecorder.typeId)!;
      expect(node.version, AudFileRecorder.version);
      expect(node.vendor, 'Audanika');
      expect(node.params, AudFileRecorder.paramDescriptors);
      expect([for (final p in node.params) p.id], AudFileRecorder.params);
      expect(node.inputBuses, hasLength(AudFileRecorder.maxBuses));
      for (final (i, bus) in node.inputBuses.indexed) {
        expect(
          (bus.id, bus.minChannels, bus.maxChannels, bus.defaultChannels),
          ('in$i', 1, 8, 2),
        );
        expect(bus.optional, isTrue);
      }
      expect(node.outputBuses, isEmpty);
      expect(node.stringKeys.single.id, AudFileRecorder.files);
    });

    test('trim(bus) names the parameter of the bus', () {
      expect(AudFileRecorder.trim(0), 'trim0');
      expect(AudFileRecorder.trim(7), 'trim7');
      expect(() => AudFileRecorder.trim(8), throwsRangeError);
      expect(() => AudFileRecorder.trim(-1), throwsRangeError);
    });
  });
}
