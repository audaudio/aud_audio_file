// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'dart:async';
import 'dart:io';

import 'package:aud_audio/aud_audio_ffi.dart';
import 'package:aud_audio_file/aud_audio_file_ffi.dart';

// #############################################################################
/// What a take of the loop-back shows.
typedef LoopBackResult = ({
  AudTake take,

  /// How many frames later than it was played the click is in the file, the
  /// reported round trip taken off; negative when it came earlier.
  int? offset,

  /// The frame of the file the sound begins at.
  int soundFrame,

  /// The round trip the engine reported when the take started.
  int roundTrip,
});

// #############################################################################
/// Plays a click and records what comes back through the input: a cable, the
/// air between speaker and microphone, or the null device, whose output is
/// its input.
class LoopBack {
  /// Prepares and starts an engine on the null device or the device.
  LoopBack({required bool nullDevice, required this.folder})
    : engine = AudEngine(
        config: AudEngineConfig(
          backend: nullDevice ? AudIoBackend.nullDevice : AudIoBackend.platform,
          inputChannels: 1,
          measurement: true,
        ),
        packages: [
          AudNativeNodePackage(
            AudAudioFilePackage.name,
            AudAudioFilePackage.register,
          ),
        ],
      ) {
    engine.prepare();
    _click = _oscillator(frequency: 1000);
    graph.setParam(_click, 'waveform', 2);
    _tone = _oscillator(frequency: 440);
    final mixer = graph.createNode('aud.graph.mixer');
    final node = graph.createNode(
      AudFileRecorder.typeId,
      inputChannels: List.filled(AudFileRecorder.maxBuses, 1),
    );
    graph.transaction(
      (tx) => tx
        ..connect(_click, mixer)
        ..connect(_tone, mixer, toBus: 1)
        ..connect(mixer, graph.io)
        ..connect(graph.io, node),
    );
    recorder = AudTakeRecorder(graph, node);
    engine.start();
  }

  /// Ends the recorder and the engine.
  void dispose() {
    recorder.dispose();
    engine.dispose();
  }

  // ...........................................................................
  /// The engine.
  final AudEngine engine;

  /// The folder of the takes.
  final Directory folder;

  /// Records the input.
  late final AudTakeRecorder recorder;

  /// The graph of the engine.
  AudGraph get graph => engine.graph;

  // ...........................................................................
  /// Asks for the microphone and opens the input; throws without it.
  Future<void> openInput() async {
    await engine.session.requestPermission();
    await engine.openInput();
  }

  /// Plays a quiet tone, to listen for a click when the input opens.
  set tone(bool on) =>
      graph.setParam(_tone, 'amplitude', on ? 0.1 : 0, rampFrames: 480);

  /// Plays the click and records half a second around it.
  Future<LoopBackResult> recordClick() {
    final rate = graph.sampleRate;
    final at = graph.samplePosition + rate ~/ 5;
    final lead = rate ~/ 10;
    final roundTrip = engine.roundTripFrames;
    _playClick(at);
    return _result(
      recorder.record(
        files: [_path('click')],
        start: at - lead,
        frames: rate ~/ 2,
        shift: roundTrip,
      ),
      at: at,
      roundTrip: roundTrip,
    );
  }

  /// Waits for a sound at [threshold] dBFS and records a second of it, with
  /// 200 ms before it. With [click] the page plays the sound itself.
  Future<LoopBackResult> arm({required double threshold, bool click = false}) {
    final rate = graph.sampleRate;
    final at = graph.samplePosition + rate ~/ 2;
    final roundTrip = engine.roundTripFrames;
    final taken = recorder.arm(
      files: [_path('armed')],
      triggerBus: 0,
      threshold: threshold,
      preRollFrames: rate ~/ 5,
      maxFrames: rate.toInt(),
      shift: roundTrip,
    );
    if (click) _playClick(at);
    return _result(taken, at: click ? at : null, roundTrip: roundTrip);
  }

  // ######################
  // Private
  // ######################

  late final AudNode _click;
  late final AudNode _tone;

  String _path(String name) => '${folder.path}/$name.flac';

  AudNode _oscillator({required double frequency}) {
    final node = graph.createNode('aud.graph.oscillator');
    graph
      ..setParam(node, 'frequency', frequency)
      ..setParam(node, 'amplitude', 0);
    return node;
  }

  /// A millisecond of a square wave: its first sample is as loud as the rest.
  void _playClick(int at) {
    final end = at + graph.sampleRate ~/ 1000;
    graph
      ..setParam(_click, 'amplitude', 0.5, at: AudTimestamp.sample(at))
      ..setParam(_click, 'amplitude', 0, at: AudTimestamp.sample(end));
  }

  Future<LoopBackResult> _result(
    Future<AudTake> taken, {
    required int? at,
    required int roundTrip,
  }) async {
    final take = await taken;
    var soundFrame = 0;
    if (take.buses.isNotEmpty) {
      final bus = take.buses.single;
      final samples = (await AudAudioFile.read(bus.file)).channels.single;
      soundFrame = samples.indexWhere((x) => x.abs() >= bus.peak / 2);
    }
    return (
      take: take,
      offset: at == null || take.buses.isEmpty
          ? null
          : take.start + soundFrame - at,
      soundFrame: soundFrame,
      roundTrip: roundTrip,
    );
  }
}
