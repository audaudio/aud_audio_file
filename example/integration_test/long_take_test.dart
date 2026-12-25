// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

// A take of eight buses in real time while the isolate is busy. Nothing may
// be lost:
//
//   flutter test integration_test/long_take_test.dart -d <device> \
//     --dart-define=MINUTES=10

import 'dart:async';
import 'dart:io';

import 'package:aud_audio/aud_audio_ffi.dart';
import 'package:aud_audio_file/aud_audio_file_ffi.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:integration_test/integration_test.dart';

const _minutes = int.fromEnvironment('MINUTES', defaultValue: 1);

void main() {
  IntegrationTestWidgetsFlutterBinding.ensureInitialized();

  testWidgets('loses no frame in $_minutes minutes', (tester) async {
    await tester.runAsync(() async {
      final folder = Directory.systemTemp.createTempSync('long_take_');
      final engine = AudEngine(
        config: const AudEngineConfig(
          backend: AudIoBackend.nullDevice,
          inputChannels: 1,
        ),
        packages: [
          AudNativeNodePackage(
            AudAudioFilePackage.name,
            AudAudioFilePackage.register,
          ),
        ],
      )..prepare();
      final graph = engine.graph;
      final tone = graph.createNode('aud.graph.oscillator');
      final node = graph.createNode(
        AudFileRecorder.typeId,
        inputChannels: List.filled(AudFileRecorder.maxBuses, 1),
      );
      graph.transaction((tx) {
        tx.connect(tone, graph.io);
        for (var b = 0; b < AudFileRecorder.maxBuses; b++) {
          tx.connect(graph.io, node, toBus: b);
        }
      });
      final recorder = AudTakeRecorder(graph, node);
      try {
        engine.start();
        await engine.openInput();
        final frames = (graph.sampleRate * 60 * _minutes).round();
        final files = [
          for (var b = 0; b < AudFileRecorder.maxBuses; b++)
            '${folder.path}/$b.flac',
        ];
        AudTake? take;
        unawaited(
          recorder
              .record(
                files: files,
                start: graph.samplePosition + 4800,
                frames: frames,
              )
              .then((value) => take = value),
        );
        // Busy for nine tenths of the time, in stretches longer than any
        // buffer of the device.
        final watch = Stopwatch()..start();
        while (take == null && watch.elapsed.inMinutes <= _minutes) {
          final busy = Stopwatch()..start();
          while (busy.elapsedMilliseconds < 900) {}
          await Future<void>.delayed(const Duration(milliseconds: 100));
        }
        // ignore: avoid_print
        print('AUD_LONG_TAKE $take ${engine.numbers}');
        expect(take, isNotNull);
        expect(take!.status, AudTakeStatus.complete);
        expect(take!.droppedFrames, 0);
        expect(take!.frames, frames);
        for (final file in files) {
          expect((await AudAudioFile.info(file)).frames, frames);
        }
      } finally {
        recorder.dispose();
        engine.dispose();
        folder.deleteSync(recursive: true);
      }
    });
  }, timeout: const Timeout(Duration(minutes: _minutes + 3)));
}
