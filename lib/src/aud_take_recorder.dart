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
  }

  // ...........................................................................
  /// The graph of the node.
  final AudGraph graph;

  /// The recorder node.
  final AudNode node;

  /// Whether a take runs or waits for its start.
  bool get isRecording => _completer != null;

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

  /// Ends the take before the sample position [at] of the engine, which the
  /// shift of the take is added to; without it, or when it has passed, now.
  /// Does nothing without a take.
  void stop({int? at}) => _send('/stop', [?at]);

  /// Ends the take and deletes its files. Does nothing without a take.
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
  final Map<int, AudTakeBus> _buses = {};
  int _messagesDropped = 0;
  bool _isDisposed = false;

  // ...........................................................................
  Future<AudTake> _begin(
    List<String?> files,
    int start,
    String path,
    List<Object?> arguments,
  ) {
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

  void _onFinished(List<int> arguments) {
    final [start, frames, code, dropped] = arguments;
    final status = AudTakeStatus.fromCode(code);
    // A bus that is missing was lost on the way; the watch asks again.
    if (status != AudTakeStatus.cancelled &&
        _buses.length != _files.nonNulls.length) {
      return;
    }
    _forgetFiles();
    _end().complete(
      AudTake(
        start: start,
        frames: frames,
        status: status,
        droppedFrames: dropped,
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
      AudTake(start: _start, frames: 0, status: AudTakeStatus.cut),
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
