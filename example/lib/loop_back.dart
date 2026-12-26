// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'dart:async';
import 'dart:io';
import 'dart:math';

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
/// What [LoopBack.recordTakes] recorded: a file per input, from the same frame
/// on, and the outline of each file.
typedef TakesResult = ({AudTake take, List<List<double>> outlines});

// #############################################################################
/// Plays a click and records what comes back through the input: a cable, the
/// air between speaker and microphone, or the null device, whose output is
/// its input. Records two channels of the input as two takes, too.
class LoopBack {
  /// Prepares and starts an engine on the null device or the device.
  LoopBack({required this.nullDevice, required this.folder})
    : engine = AudEngine(
        config: AudEngineConfig(
          backend: nullDevice ? AudIoBackend.nullDevice : AudIoBackend.platform,
          inputBuses: _inputBuses,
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
    _testTones = [
      for (final frequency in testFrequencies)
        _oscillator(frequency: frequency),
    ];
    final mixer = graph.createNode('aud.graph.mixer');
    final sides = [
      for (final pan in const [-1.0, 1.0]) _pan(pan),
    ];
    final node = graph.createNode(
      AudFileRecorder.typeId,
      inputChannels: List.filled(AudFileRecorder.maxBuses, 1),
    );
    graph.transaction((tx) {
      tx
        ..connect(_click, mixer)
        ..connect(_tone, mixer, toBus: 1)
        ..connect(mixer, graph.io);
      for (final (take, side) in sides.indexed) {
        tx
          ..connect(_testTones[take], side)
          ..connect(side, mixer, toBus: 2 + take)
          ..connect(graph.io, node, fromBus: take, toBus: take);
      }
    });
    recorder = AudTakeRecorder(graph, node);
    engine.start();
  }

  /// Ends the recorder and the engine.
  void dispose() {
    recorder.dispose();
    engine.dispose();
  }

  // ...........................................................................
  /// The takes [recordTakes] records at once.
  static const int takes = 2;

  /// The tones [recordTakes] plays on the null device, one per channel, so
  /// that each take has a source of its own.
  static const List<double> testFrequencies = [440, 880];

  /// Whether the engine runs on the null device.
  final bool nullDevice;

  /// The engine.
  final AudEngine engine;

  /// The folder of the takes.
  final Directory folder;

  /// Records the input.
  late final AudTakeRecorder recorder;

  /// The graph of the engine.
  AudGraph get graph => engine.graph;

  // ...........................................................................
  /// The inputs to choose from.
  List<AudIoDevice> get inputs => [
    for (final device in engine.devices)
      if (device.directions.hasInput) device,
  ];

  /// The input the engine records from, or will once it is open; null when
  /// there is none.
  AudIoDevice? get input {
    final chosen = engine.routing.chosenInput;
    return engine.routing.input ??
        inputs
            .where((d) => chosen == null ? d.isDefaultInput : d.id == chosen)
            .firstOrNull;
  }

  /// The channel of the input, from 0, each take records. The click is
  /// recorded from that of the first.
  List<int> get channels => [
    for (final route in _inputMap.routes) route.deviceChannel,
  ];

  /// Records the take [take], from 0, from the channel [channel] of the
  /// input, from 0.
  void setChannel(int take, int channel) {
    final routes = [..._inputMap.routes];
    routes[take] = AudChannelRoute(
      bus: take,
      busChannel: 0,
      deviceChannel: channel,
    );
    engine.setInputMap(_inputMap = AudChannelMap(routes));
  }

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

  /// Records the two channels of the input into a file each, from the same
  /// frame on, until [stopTakes]. On the null device it plays a tone on each
  /// channel meanwhile.
  Future<TakesResult> recordTakes() async {
    _isRecordingTakes = true;
    if (nullDevice) _setTestTones(on: true);
    final AudTake take;
    try {
      take = await recorder.record(
        files: [for (var i = 1; i <= takes; i++) _path('take$i')],
        start: graph.samplePosition + graph.sampleRate ~/ 10,
        shift: engine.roundTripFrames,
      );
    } finally {
      _isRecordingTakes = false;
      if (nullDevice) _setTestTones(on: false);
    }
    return (
      take: take,
      outlines: [
        for (final bus in take.buses)
          await outlineOf(bus.file, frames: take.frames),
      ],
    );
  }

  /// Whether [recordTakes] records.
  bool get isRecordingTakes => _isRecordingTakes;

  /// Ends the takes of [recordTakes].
  void stopTakes() => recorder.stop();

  /// The largest absolute sample in each of [columns] parts of a file with one
  /// channel and [frames] frames.
  static Future<List<double>> outlineOf(
    String path, {
    required int frames,
    int columns = 200,
  }) async {
    final outline = List.filled(columns, 0.0);
    var frame = 0;
    await for (final block in AudAudioFile.blocks(path)) {
      for (final sample in block.channels.first) {
        final column = min(frame++ * columns ~/ frames, columns - 1);
        outline[column] = max(outline[column], sample.abs());
      }
    }
    return outline;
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

  static const List<int> _inputBuses = [1, 1];

  late final AudNode _click;
  late final AudNode _tone;
  late final List<AudNode> _testTones;
  bool _isRecordingTakes = false;
  AudChannelMap _inputMap = AudChannelMap.consecutive(_inputBuses);

  String _path(String name) => '${folder.path}/$name.flac';

  AudNode _oscillator({required double frequency}) {
    final node = graph.createNode('aud.graph.oscillator');
    graph
      ..setParam(node, 'frequency', frequency)
      ..setParam(node, 'amplitude', 0);
    return node;
  }

  /// A node that puts a mono sound on one side.
  AudNode _pan(double pan) {
    final node = graph.createNode(AudPan.typeId, inputChannels: const [1]);
    graph.setParam(node, AudPan.pan, pan);
    return node;
  }

  void _setTestTones({required bool on}) {
    for (final tone in _testTones) {
      graph.setParam(tone, 'amplitude', on ? 0.1 : 0, rampFrames: 480);
    }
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
