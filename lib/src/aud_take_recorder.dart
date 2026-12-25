// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'dart:async';

import 'package:aud_audio_core/aud_audio_core.dart';
import 'package:aud_audio_graph/aud_audio_graph.dart';

import 'aud_file_exception.dart';
import 'aud_file_recorder.dart';
import 'aud_take.dart';

// #############################################################################
/// Records takes with an [AudFileRecorder] node: from a frame to a frame, up
/// to eight buses at once.
///
/// ```dart
/// final recorder = AudTakeRecorder(engine.graph, node);
/// final take = await recorder.record(
///   files: ['/path/voice.flac'],
///   start: engine.graph.samplePosition + 4800,
///   frames: 96000,
///   shift: engine.roundTripFrames,
/// );
/// ```
///
/// [arm] waits for a sound instead of a frame, and keeps the time before it.
///
/// The files are complete when the future completes. It completes for every
/// take, also one that was cut; [AudTake.status] tells how it ended.
///
/// The graph has to take its messages: it listens, or somebody calls `pump`.
class AudTakeRecorder {
  /// Records with [node], a node of the type [AudFileRecorder.typeId] in
  /// [graph]. One recorder per node.
  AudTakeRecorder(this.graph, this.node) {
    if (node.typeId != AudFileRecorder.typeId) {
      throw ArgumentError.value(node, 'node', 'No ${AudFileRecorder.typeId}');
    }
    _subscription = graph.messages
        .where((message) => message.node == node.handle)
        .listen(_onMessage, onDone: _onGone);
  }

  // ...........................................................................
  /// Ends the recorder. A take that runs stops and its future completes with
  /// [AudTakeStatus.cut]; its files keep what they hold.
  void dispose() {
    if (_isDisposed) return;
    _isDisposed = true;
    stop();
    _onGone();
    unawaited(_subscription.cancel());
    unawaited(_triggered.close());
  }

  // ...........................................................................
  /// The graph of the node.
  final AudGraph graph;

  /// The recorder node.
  final AudNode node;

  /// Whether a take runs or waits for its start, or the recorder is armed.
  bool get isRecording => _completer != null;

  /// Whether the recorder is armed and the level did not rise yet.
  bool get isArmed => isRecording && _preRoll != null && _triggerFrame == null;

  /// The sample position whose level started a take of [arm], the moment it
  /// starts.
  Stream<int> get triggered => _triggered.stream;

  // ...........................................................................
  /// Records the buses of the node into [files] - one path per bus, null
  /// leaves the bus out - from the sample position [start] of the engine on.
  ///
  /// - [frames] the length of the files; null records until [stop]
  /// - [shift] how many frames later than the engine played it a sound
  ///   arrives. `AudEngine.roundTripFrames` puts what comes back through an
  ///   input to the place where it was played.
  ///
  /// A [start] that has passed is the next block; [AudTake.start] tells.
  /// Existing files are replaced. Throws an [AudFileException] when a file
  /// cannot be created - none is left then - and a [StateError] while a take
  /// runs.
  Future<AudTake> record({
    required List<String?> files,
    required int start,
    int? frames,
    int shift = 0,
  }) {
    if (frames != null && frames < 1) {
      throw ArgumentError.value(frames, 'frames', 'Has to be above 0');
    }
    return _begin(files, start, '/record', [start, frames ?? 0, shift]);
  }

  /// Waits until the level of the input bus [triggerBus] rises to
  /// [threshold] and records the buses into [files], as [record] does, from
  /// [preRollFrames] before that sample on.
  ///
  /// - [threshold] in dBFS behind the trim of the bus, -60 to -12, compared
  ///   sample by sample over all its channels
  /// - [maxFrames] the length of the files, the pre-roll included; [stop]
  ///   ends the take earlier
  /// - [preRollFrames] up to half a second. Time before the call is silence
  /// - [shift] is taken off [AudTake.start] and [AudTake.triggerFrame], as in
  ///   [record]
  ///
  /// The level has to stay 6 dB below the threshold for 50 ms first, so a
  /// tone that sounds already starts nothing. Hum or an offset above the
  /// threshold keeps the recorder waiting; [cancel] and [stop] disarm it.
  Future<AudTake> arm({
    required List<String?> files,
    required int triggerBus,
    required double threshold,
    required int maxFrames,
    int preRollFrames = 0,
    int shift = 0,
  }) {
    RangeError.checkValueInInterval(
      triggerBus,
      0,
      AudFileRecorder.maxBuses - 1,
      'triggerBus',
    );
    if (!(threshold >= -60 && threshold <= -12)) {
      throw ArgumentError.value(threshold, 'threshold', 'Has to be -60 to -12');
    }
    RangeError.checkValueInInterval(
      preRollFrames,
      0,
      graph.sampleRate ~/ 2,
      'preRollFrames',
    );
    if (maxFrames <= preRollFrames) {
      throw ArgumentError.value(
        maxFrames,
        'maxFrames',
        'Has to be above preRollFrames',
      );
    }
    return _begin(files, graph.samplePosition - shift, '/arm', [
      triggerBus,
      threshold,
      preRollFrames,
      maxFrames,
      shift,
    ], preRoll: preRollFrames);
  }

  /// Ends the take before the sample position [at] of the engine, which the
  /// shift of the take is added to; without it, or when it has passed, now.
  /// Disarms like [cancel] before the level rose. Does nothing without a take.
  void stop({int? at}) => _send('/stop', [?at]);

  /// Ends the take, or disarms, and deletes the files. Does nothing without a take.
  void cancel() => _send('/cancel');

  // ######################
  // Private
  // ######################

  /// How often a take that runs looks whether an answer was lost or the node
  /// went.
  static const Duration _watchPeriod = Duration(milliseconds: 100);

  late final StreamSubscription<AudNodeMessage> _subscription;
  Completer<AudTake>? _completer;
  Timer? _watch;
  List<String?> _files = const [];
  int _start = 0;
  int? _preRoll;
  int? _triggerFrame;
  final StreamController<int> _triggered = StreamController.broadcast();
  final Map<int, AudTakeBus> _buses = {};
  int _messagesDropped = 0;
  bool _isDisposed = false;

  // ...........................................................................
  Future<AudTake> _begin(
    List<String?> files,
    int start,
    String path,
    List<Object?> arguments, {
    int? preRoll,
  }) {
    if (_isDisposed) throw StateError('The recorder is disposed');
    if (isRecording) throw StateError('A take runs');
    _checkFiles(files);
    // Answers that still wait belong to what was before.
    graph.pump();
    final lines = files.map((file) => file ?? '').join('\n');
    try {
      graph.setString(node, AudFileRecorder.files, lines);
    } on AudGraphException catch (e) {
      AudFileException.check(e.code, 'create the files of a take', lines);
    }
    _files = List.of(files);
    _start = start;
    _preRoll = preRoll;
    _triggerFrame = null;
    _buses.clear();
    _messagesDropped = graph.stats.messagesDropped;
    try {
      graph.sendMessage(node, AudOscMessage(path, arguments));
    } catch (_) {
      _forgetFiles();
      rethrow;
    }
    final completer = _completer = Completer<AudTake>();
    _watch = Timer.periodic(_watchPeriod, (_) => _look());
    return completer.future;
  }

  void _checkFiles(List<String?> files) {
    final paths = files.nonNulls;
    if (files.length > AudFileRecorder.maxBuses ||
        paths.isEmpty ||
        paths.any((path) => path.isEmpty || path.contains('\n')) ||
        paths.toSet().length != paths.length) {
      throw ArgumentError.value(
        files,
        'files',
        'Takes 1 to ${AudFileRecorder.maxBuses} different paths',
      );
    }
  }

  /// The setting belongs to one take: a graph that is saved and loaded later
  /// shall not create its files again. Deletes files nothing was recorded
  /// into.
  void _forgetFiles() {
    if (!_isGone) graph.setString(node, AudFileRecorder.files, '');
  }

  bool get _isGone => graph.isDisposed || !graph.nodes.contains(node);

  void _send(String path, [List<Object?> arguments = const []]) {
    if (!isRecording || _isGone) return;
    graph.sendMessage(node, AudOscMessage(path, arguments));
  }

  // ...........................................................................
  void _onMessage(AudNodeMessage message) {
    if (!isRecording) return;
    final arguments = message.arguments;
    switch (message.path) {
      case '/error':
        final code = arguments[1]! as int;
        _forgetFiles();
        _end().completeError(
          AudFileException(
            code,
            'Could not start the take: ${AudAbi.resultName(code)}',
            _files.nonNulls.join('\n'),
          ),
          StackTrace.current,
        );
      case '/triggered':
        _onTriggered(arguments.single! as int);
      case '/finished':
        _onFinished(arguments.cast<int>());
      case final path when path.startsWith('/bus'):
        final bus = int.parse(path.substring(4));
        _buses[bus] = AudTakeBus(
          bus: bus,
          file: _files[bus]!,
          peak: arguments[0]! as double,
          clipped: arguments[1]! as int,
        );
    }
  }

  /// The node repeats the message when an answer was lost.
  void _onTriggered(int frame) {
    if (_triggerFrame != null) return;
    _triggerFrame = frame;
    _triggered.add(frame);
  }

  void _onFinished(List<int> arguments) {
    final [start, frames, code, dropped] = arguments;
    final status = AudTakeStatus.fromCode(code);
    // A bus that is missing was lost on the way; the watch asks again.
    if (status != AudTakeStatus.cancelled &&
        !(status == AudTakeStatus.cut && _preRoll != null && frames == 0) &&
        _buses.length != _files.nonNulls.length) {
      return;
    }
    // Even when the message of the trigger was lost.
    if (_preRoll case final preRoll? when _buses.isNotEmpty) {
      _onTriggered(start + preRoll);
    }
    _forgetFiles();
    _end().complete(
      AudTake(
        start: start,
        frames: frames,
        status: status,
        droppedFrames: dropped,
        triggerFrame: _triggerFrame,
        buses: [for (final bus in _buses.keys.toList()..sort()) _buses[bus]!],
      ),
    );
  }

  /// The queue of answers drops what does not fit, e.g. while the isolate is
  /// busy; the node repeats its last answer then. A node that was removed
  /// answers no more.
  void _look() {
    if (_isGone) return _onGone();
    final dropped = graph.stats.messagesDropped;
    if (dropped == _messagesDropped) return;
    _messagesDropped = dropped;
    _send('/report');
  }

  void _onGone() {
    if (!isRecording) return;
    _end().complete(
      AudTake(
        start: _start,
        frames: 0,
        status: AudTakeStatus.cut,
        triggerFrame: _triggerFrame,
      ),
    );
  }

  Completer<AudTake> _end() {
    final completer = _completer!;
    _completer = null;
    _watch?.cancel();
    _watch = null;
    return completer;
  }
}
