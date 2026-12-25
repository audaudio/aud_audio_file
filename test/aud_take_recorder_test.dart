// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'dart:async';
import 'dart:io';
import 'dart:typed_data';

import 'package:aud_audio/aud_audio_ffi.dart';
import 'package:aud_audio_file/aud_audio_file_ffi.dart';
import 'package:test/test.dart';

import 'test_files.dart';

void main() {
  late String folder;

  setUp(() => folder = createFolder().path);

  String pathOf(String name) => '$folder/$name.flac';

  /// A graph whose inputs - mono - run into a recorder, rendered offline.
  _Rig open({int buses = 1, int replyCapacity = 0, bool listen = false}) {
    final graph = AudGraphFfi(
      listen: listen,
      maxFrames: 256,
      inputChannels: List.filled(buses, 1),
      outputChannels: const [1],
      options: AudGraphOptions(replyCapacity: replyCapacity),
    );
    addTearDown(graph.dispose);
    AudAudioFilePackage.registerWith(graph.hostApi);
    final node = graph.createNode(
      AudFileRecorder.typeId,
      inputChannels: List.filled(AudFileRecorder.maxBuses, 1),
    );
    graph.transaction((tx) {
      for (var b = 0; b < buses; b++) {
        tx.connect(graph.io, node, fromBus: b, toBus: b);
      }
    });
    graph.start();
    final recorder = AudTakeRecorder(graph, node);
    addTearDown(recorder.dispose);
    return _Rig(graph, node, recorder);
  }

  Float32List samplesOf(String path) =>
      AudAudioFileFfi.readSync(path).channels.single;

  group('AudTakeRecorder', () {
    group('record()', () {
      test('writes the buses from a frame to a frame', () async {
        final rig = open(buses: 3);
        final input = noise(channels: 3, frames: 20000).channels;
        rig.graph.setParam(rig.node, AudFileRecorder.limit, -6);
        rig.play(cut(noise(channels: 3, frames: 512), 0));
        final taken = rig.recorder.record(
          files: [pathOf('a'), null, pathOf('c')],
          start: 1512,
          frames: 10000,
          shift: 100,
        );
        expect(rig.recorder.isRecording, isTrue);
        rig.play(input);
        final take = await taken;
        expect(rig.recorder.isRecording, isFalse);
        expect(take.status, AudTakeStatus.complete);
        expect(take.isComplete, isTrue);
        expect((take.start, take.frames, take.droppedFrames), (1512, 10000, 0));
        expect(
          [for (final bus in take.buses) (bus.bus, bus.file)],
          [(0, pathOf('a')), (2, pathOf('c'))],
        );
        for (final bus in take.buses) {
          final expected = input[bus.bus].sublist(1100, 11100);
          expect(samplesOf(bus.file), expected);
          expect(bus.peak, expected.map((x) => x.abs()).reduce(_max));
          expect(
            bus.clipped,
            expected.where((x) => x.abs() >= 0.501187).length,
          );
        }
      });

      test('until stop(), at a frame or now', () async {
        final rig = open();
        for (final (at, frames) in [(700, 600), (null, 2000)]) {
          final start = rig.graph.samplePosition;
          final taken = rig.recorder.record(files: [pathOf('a')], start: start);
          if (at == null) rig.play(cut(noise(channels: 1), 0, 2000));
          rig.recorder.stop(at: at == null ? null : start + frames);
          rig.play(cut(noise(channels: 1), 0, 2000));
          final take = await taken;
          expect((take.start, take.frames), (start, frames));
          expect(samplesOf(pathOf('a')), hasLength(frames));
        }
      });

      test('works again after a file that cannot be created', () async {
        final rig = open(buses: 2);
        final missing = '$folder/missing/a.flac';
        expect(
          () => rig.recorder.record(files: [pathOf('a'), missing], start: 0),
          throwsFileError(AUD_ERROR_NOT_FOUND, '${pathOf('a')}\n$missing'),
        );
        expect(rig.recorder.isRecording, isFalse);
        expect(File(pathOf('a')).existsSync(), isFalse);
        final taken = rig.recorder.record(
          files: [pathOf('a')],
          start: 0,
          frames: 100,
        );
        rig.play(noise(frames: 256).channels);
        expect((await taken).isComplete, isTrue);
        // The graph keeps no files it would create again when it is loaded.
        expect(
          rig.graph.toDocument().toJson().toString(),
          isNot(contains('.flac')),
        );
      });

      test('refuses what no take can be', () async {
        final rig = open();
        for (final files in [
          <String?>[],
          <String?>[null],
          <String?>[''],
          <String?>['a\nb'],
          <String?>['a', 'a'],
          List<String?>.generate(9, (i) => '$i'),
        ]) {
          expect(
            () => rig.recorder.record(files: files, start: 0),
            throwsArgumentError,
          );
        }
        expect(
          () => rig.recorder.record(files: ['a'], start: 0, frames: 0),
          throwsArgumentError,
        );
        final taken = rig.recorder.record(files: [pathOf('a')], start: 0);
        expect(
          () => rig.recorder.record(files: [pathOf('b')], start: 0),
          throwsStateError,
        );
        rig.recorder.cancel();
        rig.play([Float32List(256)]);
        await taken;
        expect(
          () => AudTakeRecorder(rig.graph, rig.graph.io),
          throwsArgumentError,
        );
      });

      test('leaves no file when the message cannot be sent', () {
        final rig = open();
        // The queue of messages for the node is full.
        for (var i = 0; ; i++) {
          try {
            rig.graph.sendMessage(rig.node, AudOscMessage('/nothing'));
          } on AudGraphException {
            break;
          }
        }
        expect(
          () => rig.recorder.record(files: [pathOf('a')], start: 0),
          throwsA(isA<AudGraphException>()),
        );
        expect(rig.recorder.isRecording, isFalse);
        expect(File(pathOf('a')).existsSync(), isFalse);
      });

      test('throws when the node cannot start the take', () async {
        final rig = open();
        // Somebody else started a take with the files of this one.
        final taken = rig.recorder.record(files: [pathOf('a')], start: 1 << 60);
        final thrown = expectLater(
          taken,
          throwsFileError(AUD_ERROR_INVALID_ARGUMENT, pathOf('a')),
        );
        rig.play([Float32List(256)]);
        await thrown;
        expect(rig.recorder.isRecording, isFalse);
        expect(File(pathOf('a')).existsSync(), isFalse);
      });
    });

    group('arm()', () {
      Float32List toneFrom(int at, {int frames = 20000}) =>
          Float32List(frames)..fillRange(at, frames, 0.5);

      Future<AudTake> arm(
        _Rig rig, {
        List<String?>? files,
        int triggerBus = 0,
        double threshold = -20,
        int maxFrames = 5000,
        int preRollFrames = 1000,
        int shift = 0,
      }) => rig.recorder.arm(
        files: files ?? [pathOf('a')],
        triggerBus: triggerBus,
        threshold: threshold,
        maxFrames: maxFrames,
        preRollFrames: preRollFrames,
        shift: shift,
      );

      test('starts a take when the level rises', () async {
        final rig = open(buses: 2);
        final triggers = <int>[];
        rig.recorder.triggered.listen(triggers.add);
        final taken = arm(
          rig,
          files: [pathOf('a'), pathOf('b')],
          triggerBus: 1,
          shift: 30,
        );
        expect(rig.recorder.isRecording, isTrue);
        expect(rig.recorder.isArmed, isTrue);
        final other = noise(channels: 1, frames: 12000).channels.single;
        rig.play([other, toneFrom(9000, frames: 12000)]);
        expect(rig.recorder.isArmed, isFalse);
        expect(rig.recorder.isRecording, isTrue);
        await Future<void>.delayed(Duration.zero);
        expect(triggers, [8970]);
        rig.play([Float32List(5000), Float32List(5000)]);
        final take = await taken;
        expect(rig.recorder.isRecording, isFalse);
        expect(take.isComplete, isTrue);
        expect(
          (take.start, take.triggerFrame, take.frames),
          (7970, 8970, 5000),
        );
        final file = samplesOf(pathOf('b'));
        expect(file.indexWhere((x) => x > 0.1), 1000);
        expect(samplesOf(pathOf('a')).sublist(0, 4000), other.sublist(8000));
        expect(triggers, hasLength(1));
        // A take by record has no trigger.
        final next = rig.recorder.record(
          files: [pathOf('a')],
          start: 0,
          frames: 10,
        );
        expect(rig.recorder.isArmed, isFalse);
        rig.play([Float32List(256)]);
        expect((await next).triggerFrame, isNull);
      });

      test('is disarmed by cancel() and stop()', () async {
        final rig = open();
        for (final disarm in [rig.recorder.cancel, rig.recorder.stop]) {
          final taken = arm(rig);
          rig.play([Float32List(4000)]);
          expect(rig.recorder.isArmed, isTrue);
          disarm();
          rig.play([Float32List(256)]);
          final take = await taken;
          expect(take.status, AudTakeStatus.cancelled);
          expect((take.frames, take.triggerFrame), (0, null));
          expect(File(pathOf('a')).existsSync(), isFalse);
          expect(rig.recorder.isArmed, isFalse);
        }
      });

      test('is disarmed as cut when the stream breaks', () async {
        final rig = open();
        final taken = arm(rig);
        rig.play([Float32List(4000)]);
        rig.graph.suspend();
        rig.graph.prepare(sampleRate: 44100, maxFrames: 256);
        rig.graph.resume();
        rig.play([Float32List(256)]);
        final take = await taken;
        expect(take.status, AudTakeStatus.cut);
        expect((take.frames, take.triggerFrame), (0, null));
        expect(File(pathOf('a')).existsSync(), isFalse);
      });

      test('tells the trigger also when its message was lost', () async {
        final rig = open(replyCapacity: 2);
        final other = rig.graph.createNode(AudFileRecorder.typeId);
        rig.graph.transaction((_) {});
        void fillAnswers() {
          for (var i = 0; i < 2; i++) {
            rig.graph.sendMessage(other, AudOscMessage('/record'));
          }
        }

        // Asked again while the take runs.
        var taken = arm(rig);
        rig.play([Float32List(5000)]);
        fillAnswers();
        AudOfflineRenderer(rig.graph).render(
          frames: 256,
          inputs: [
            [toneFrom(0, frames: 256)],
          ],
        );
        expect(await rig.until(rig.recorder.triggered.first), 5000);
        rig.play([Float32List(5000)]);
        expect((await rig.until(taken)).triggerFrame, 5000);

        // Told by the end of the take.
        taken = arm(rig, preRollFrames: 10, maxFrames: 1000);
        rig.play([Float32List(5000)]);
        final at = rig.graph.samplePosition;
        fillAnswers();
        AudOfflineRenderer(rig.graph).render(
          frames: 256,
          inputs: [
            [toneFrom(0, frames: 256)],
          ],
        );
        final told = rig.recorder.triggered.first;
        rig.play([Float32List(5000)]);
        expect((await rig.until(taken)).triggerFrame, at);
        expect(await told, at);
      });

      test('refuses what the node cannot wait for', () async {
        final rig = open();
        expect(() => arm(rig, threshold: -70), throwsArgumentError);
        expect(() => arm(rig, threshold: -11), throwsArgumentError);
        expect(() => arm(rig, threshold: double.nan), throwsArgumentError);
        expect(() => arm(rig, triggerBus: 8), throwsRangeError);
        expect(() => arm(rig, preRollFrames: -1), throwsRangeError);
        expect(
          () => arm(rig, preRollFrames: 24001, maxFrames: 48000),
          throwsRangeError,
        );
        expect(() => arm(rig, maxFrames: 1000), throwsArgumentError);
        expect(rig.recorder.isRecording, isFalse);
        final taken = arm(rig);
        expect(() => arm(rig), throwsStateError);
        expect(
          () => rig.recorder.record(files: [pathOf('b')], start: 0),
          throwsStateError,
        );
        rig.recorder.cancel();
        rig.play([Float32List(256)]);
        await taken;
      });
    });

    test('cancel() deletes the files', () async {
      final rig = open();
      final taken = rig.recorder.record(files: [pathOf('a')], start: 100);
      rig.play(cut(noise(channels: 1), 0, 2000));
      expect(File(pathOf('a')).existsSync(), isTrue);
      rig.recorder.cancel();
      rig.play([Float32List(256)]);
      final take = await taken;
      expect(take.status, AudTakeStatus.cancelled);
      expect((take.start, take.frames, take.buses.length), (100, 0, 0));
      expect(File(pathOf('a')).existsSync(), isFalse);
      // Without a take nothing is sent.
      rig.recorder
        ..cancel()
        ..stop();
      expect(rig.graph.messages, isNotNull);
    });

    test('takes no answer of before for its own', () async {
      final rig = open();
      // Refused: there are no files. Nobody takes the answer.
      rig.graph.sendMessage(rig.node, AudOscMessage('/record'));
      AudOfflineRenderer(rig.graph).render(frames: 64);
      final taken = rig.recorder.record(
        files: [pathOf('a')],
        start: 64,
        frames: 100,
      );
      rig.play([Float32List(256)]);
      expect((await taken).isComplete, isTrue);
    });

    test('asks again when an answer was lost', () async {
      final rig = open(replyCapacity: 2);
      Future<AudTake> record() => rig.recorder.record(
        files: [pathOf('a')],
        start: rig.graph.samplePosition,
        frames: 200,
      );
      // Another node, whose answers fill the queue: the end of the take, or
      // the end and the level, find no room.
      final other = rig.graph.createNode(AudFileRecorder.typeId);
      rig.graph.transaction((_) {});
      for (final lost in [1, 2]) {
        final dropped = rig.graph.stats.messagesDropped;
        final taken = record();
        for (var i = 0; i < lost; i++) {
          rig.graph.sendMessage(other, AudOscMessage('/record'));
        }
        AudOfflineRenderer(rig.graph).render(
          frames: 256,
          blockFrames: 64,
          inputs: [cut(noise(channels: 1), 0, 256)],
        );
        expect(rig.graph.stats.messagesDropped, dropped + lost);
        final take = await rig.until(taken);
        expect(take.isComplete, isTrue);
        expect(take.frames, 200);
        expect(take.buses, hasLength(1));
      }
    });

    group('completes a take as cut', () {
      test('when the node is removed', () async {
        final rig = open();
        final taken = rig.recorder.record(files: [pathOf('a')], start: 5);
        rig.play(cut(noise(channels: 1), 0, 2000));
        rig.graph.transaction((tx) => tx.remove(rig.node));
        final take = await taken;
        expect(take.status, AudTakeStatus.cut);
        expect((take.start, take.frames), (5, 0));
      });

      test('when the graph is disposed', () async {
        final rig = open();
        final taken = rig.recorder.record(files: [pathOf('a')], start: 0);
        rig.play(cut(noise(channels: 1), 0, 2000));
        rig.graph.dispose();
        expect((await taken).status, AudTakeStatus.cut);
        expect(
          samplesOf(pathOf('a')),
          noise(channels: 1).channels[0].sublist(0, 2000),
        );
      });

      test('when the recorder is disposed', () async {
        final rig = open();
        final taken = rig.recorder.record(files: [pathOf('a')], start: 0);
        rig.play(cut(noise(channels: 1), 0, 2000));
        rig.recorder.dispose();
        expect((await taken).status, AudTakeStatus.cut);
        rig.play([Float32List(256)]);
        expect(samplesOf(pathOf('a')), hasLength(2000));
        expect(
          () => rig.recorder.record(files: [pathOf('a')], start: 0),
          throwsStateError,
        );
      });
    });
  });

  group('with the engine', () {
    /// An engine on the null device, whose output comes back at its input.
    Future<_Loop> loop({int bufferFrames = 256}) async {
      final engine = AudEngineFfi(
        config: AudEngineConfig(
          backend: AudIoBackend.nullDevice,
          outputChannels: 1,
          inputChannels: 1,
          bufferFrames: bufferFrames,
          maxFrames: 256,
          manualClock: true,
        ),
        packages: [
          AudNativeNodePackage(
            AudAudioFilePackage.name,
            AudAudioFilePackage.register,
          ),
        ],
      );
      addTearDown(engine.dispose);
      engine.prepare();
      final graph = engine.graph;
      final osc = graph.createNode('aud.graph.oscillator');
      final node = graph.createNode(
        AudFileRecorder.typeId,
        inputChannels: List.filled(AudFileRecorder.maxBuses, 1),
      );
      graph
        ..transaction(
          (tx) => tx
            ..connect(osc, graph.io)
            ..connect(graph.io, node),
        )
        ..setParam(osc, 'frequency', 440)
        ..setParam(osc, 'amplitude', 0);
      await engine.openInput();
      engine.start();
      final recorder = AudTakeRecorder(graph, node);
      addTearDown(recorder.dispose);
      return _Loop(engine, osc, recorder, bufferFrames);
    }

    for (final bufferFrames in [128, 256, 480]) {
      test('what it played is in the file where it was played, '
          'buffer $bufferFrames', () async {
        final rig = await loop(bufferFrames: bufferFrames);
        rig.play(10);
        final start = rig.engine.graph.samplePosition + 1000;
        final taken = rig.recorder.record(
          files: [pathOf('loop')],
          start: start,
          frames: 20000,
          shift: rig.engine.roundTripFrames,
        );
        rig.play(10);
        // The amplitude jumps from 0: the first sample that is not 0 is the
        // frame T.
        rig.engine.graph.setParam(rig.osc, 'amplitude', 0.5);
        final from = rig.output.length;
        rig.play(240);
        final take = await taken;
        expect(take.isComplete, isTrue);
        expect(take.start, start);
        final file = samplesOf(pathOf('loop'));
        final offset = start - rig.first;
        final played = rig.output.sublist(offset, offset + 20000);
        final t = played.indexWhere((x) => x.abs() > 1e-6);
        expect(t, greaterThan(from - offset - 1));
        expect(file.indexWhere((x) => x.abs() > 1e-6), t);
        for (var i = 0; i < file.length; i++) {
          // 24 bit of the file.
          expect(file[i], closeTo(played[i], 1.2e-7), reason: 'frame $i');
        }
      });
    }

    Future<AudTake> cutBy(
      _Loop rig,
      FutureOr<void> Function() change, {
      bool gone = false,
    }) async {
      rig.engine.graph.setParam(rig.osc, 'amplitude', 0.5);
      final taken = rig.recorder.record(
        files: [pathOf('cut')],
        start: rig.engine.graph.samplePosition,
      );
      rig.play(20);
      await change();
      var done = false;
      unawaited(taken.whenComplete(() => done = true));
      final deadline = DateTime.now().add(const Duration(seconds: 5));
      while (!done && DateTime.now().isBefore(deadline)) {
        if (!gone &&
            rig.engine.state == AudEngineState.running &&
            rig.engine.stream.state == AudIoState.running) {
          rig.play(1);
        }
        await Future<void>.delayed(const Duration(milliseconds: 1));
      }
      return taken.timeout(const Duration(seconds: 1));
    }

    void expectCut(_Loop rig, AudTake take, {bool reported = true}) {
      expect(take.status, AudTakeStatus.cut);
      final file = samplesOf(pathOf('cut'));
      if (reported) expect(file, hasLength(take.frames));
      expect(file.length, greaterThanOrEqualTo(20 * rig.bufferFrames));
      expect(file.map((x) => x.abs()).reduce(_max), greaterThan(0.1));
    }

    test('an interruption cuts a take', () async {
      final rig = await loop();
      final take = await cutBy(rig, () async {
        rig.engine.session.interrupt();
        await rig.engine.states.firstWhere(
          (s) => s == AudEngineState.suspended,
        );
        rig.engine.session.resume();
      });
      expectCut(rig, take);
    });

    test('another rate cuts a take', () async {
      final rig = await loop();
      final take = await cutBy(
        rig,
        () => rig.engine.session.inject(AudIoFault.sampleRate, 44100),
      );
      expectCut(rig, take);
      expect(AudAudioFileFfi.infoSync(pathOf('cut')).sampleRate, 48000);
    });

    test('closing the input cuts a take', () async {
      final rig = await loop();
      final take = await cutBy(rig, () async {
        final closing = rig.engine.closeInput();
        var closed = false;
        unawaited(closing.whenComplete(() => closed = true));
        while (!closed) {
          if (rig.engine.isInputOpen) rig.play(1);
          await Future<void>.delayed(Duration.zero);
        }
      });
      expectCut(rig, take);
    });

    test('the end of the engine cuts a take', () async {
      final rig = await loop();
      final take = await cutBy(rig, rig.engine.dispose, gone: true);
      expectCut(rig, take, reported: false);
    });

    test('a permission taken away leaves a file that opens', () async {
      final rig = await loop();
      final take = await cutBy(rig, () {
        rig.engine.session.inject(
          AudIoFault.permission,
          AudIoPermission.denied.code,
        );
        rig.engine.session.inject(AudIoFault.disconnect);
        rig.recorder.stop();
        return rig.engine.states
            .firstWhere((s) => s != AudEngineState.running)
            .then((_) => rig.engine.dispose());
      }, gone: true);
      expectCut(rig, take, reported: false);
    });
  });
}

double _max(double a, double b) => a > b ? a : b;

class _Rig {
  _Rig(this.graph, this.node, this.recorder);

  final AudGraphFfi graph;
  final AudNode node;
  final AudTakeRecorder recorder;

  /// Renders [input], one list per bus, and takes the answers.
  void play(List<Float32List> input) {
    AudOfflineRenderer(graph).render(
      frames: input.first.length,
      inputs: [
        for (var b = 0; b < graph.inputChannels.length; b++)
          [b < input.length ? input[b] : Float32List(input.first.length)],
      ],
    );
    graph.pump();
  }

  /// Renders silence until [future] completes, as a device would.
  Future<T> until<T>(Future<T> future) async {
    var done = false;
    unawaited(future.whenComplete(() => done = true));
    while (!done) {
      await Future<void>.delayed(const Duration(milliseconds: 10));
      play([Float32List(16)]);
    }
    return future;
  }
}

class _Loop {
  _Loop(this.engine, this.osc, this.recorder, this.bufferFrames);

  final AudEngineFfi engine;
  final AudNode osc;
  final AudTakeRecorder recorder;
  final int bufferFrames;

  /// What left the output, and the sample position of its first frame.
  final List<double> output = [];
  int first = 0;
  int _host = AudClock.nowNs();

  void play(int buffers) {
    for (var i = 0; i < buffers; i++) {
      final block = engine.stream.debugProcess(
        frames: bufferFrames,
        hostTimeNs: _host,
      );
      _host += (bufferFrames * 1e9 / engine.format.sampleRate).round();
      if (output.isEmpty) first = engine.graph.samplePosition - bufferFrames;
      output.addAll(block);
    }
    engine.graph.pump();
  }
}
