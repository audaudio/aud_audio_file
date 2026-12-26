// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'dart:async';
import 'dart:io';
import 'dart:math';

import 'package:material_ui/material_ui.dart';

import 'loop_back.dart';
import 'takes_view.dart';

// #############################################################################
/// Opens the input, records the click it plays and shows the offset, waits for
/// a sound, or records two channels of an input at once.
class LoopBackPage extends StatefulWidget {
  /// Creates the page.
  const LoopBackPage({super.key, this.nullDevice = true});

  /// Whether the page starts with the null device.
  final bool nullDevice;

  @override
  State<LoopBackPage> createState() => _LoopBackPageState();
}

class _LoopBackPageState extends State<LoopBackPage> {
  final Directory _folder = Directory.systemTemp.createTempSync('loop_back_');
  late bool _nullDevice = widget.nullDevice;
  late LoopBack _loop = _create();
  bool _tone = false;
  bool _busy = false;
  double _threshold = -30;
  List<String> _lines = const ['No take yet'];
  TakesResult? _takes;
  List<int> _takeChannels = const [];
  final List<StreamSubscription<void>> _changes = [];

  LoopBack _create() {
    final loop = LoopBack(nullDevice: _nullDevice, folder: _folder);
    // An input that comes, goes or opens changes what there is to choose.
    void onChange(Object _) => setState(() {});
    _changes
      ..add(loop.engine.deviceChanges.listen(onChange))
      ..add(loop.engine.routingChanges.listen(onChange));
    return loop;
  }

  void _disposeLoop() {
    for (final change in _changes) {
      unawaited(change.cancel());
    }
    _changes.clear();
    _loop.dispose();
  }

  @override
  void dispose() {
    _disposeLoop();
    unawaited(_folder.delete(recursive: true));
    super.dispose();
  }

  /// Runs [action] and shows the lines it returns, or what it throws.
  Future<void> _run(Future<List<String>?> Function() action) async {
    setState(() => _busy = true);
    List<String>? lines;
    try {
      lines = await action();
    } catch (e) {
      lines = ['$e'];
    }
    if (!mounted) return;
    setState(() {
      _busy = false;
      if (lines != null) _lines = lines;
    });
  }

  Future<List<String>?> _setInput(bool open) async {
    await (open ? _loop.openInput() : _loop.engine.closeInput());
    return null;
  }

  Future<List<String>?> _chooseInput(String? id) async {
    await _loop.engine.chooseInput(id);
    return null;
  }

  Future<List<String>?> _recordTakes() async {
    final channels = _loop.channels;
    final takes = await _loop.recordTakes();
    _takeChannels = channels;
    _takes = takes;
    return null;
  }

  List<String> _describe(LoopBackResult result) {
    final take = result.take;
    return [
      if (result.offset case final offset?) 'Offset: $offset frames',
      'Status: ${take.status.name}, ${take.frames} frames, '
          '${take.droppedFrames} dropped',
      if (take.triggerFrame case final trigger?)
        'Pre-roll: ${trigger - take.start} frames',
      for (final bus in take.buses)
        'Peak: ${bus.peak.toStringAsFixed(3)}, ${bus.clipped} clipped',
      'Sound at frame ${result.soundFrame} of the file',
      'Round trip as reported: ${result.roundTrip} frames',
    ];
  }

  // The input and the channel of each take. A channel the input does not have
  // stays chosen: its take is silent, and the routing says why.
  List<Widget> _inputChoice() {
    final channels = _loop.input?.maxInputChannels ?? 0;
    final missing = _loop.engine.routing.missingInputs;
    return [
      _Choice<String?>(
        key: const Key('input'),
        label: 'Input device',
        value: _loop.engine.routing.chosenInput,
        values: {
          null: 'System default',
          for (final device in _loop.inputs)
            device.id: '${device.name} (${device.maxInputChannels})',
        },
        onChanged: _busy ? null : (id) => _run(() => _chooseInput(id)),
      ),
      if (_loop.engine.routing.inputFellBack)
        const Text('The device is gone; this is the default input'),
      for (final (take, channel) in _loop.channels.indexed)
        _Choice<int>(
          key: Key('channel${take + 1}'),
          label: 'Take ${take + 1} records',
          value: channel,
          values: {
            for (var c = 0; c < max(channels, channel + 1); c++)
              c: 'Channel ${c + 1}',
          },
          onChanged: _busy
              ? null
              : (channel) => setState(() => _loop.setChannel(take, channel)),
        ),
      for (final route in missing)
        Text('The input has no channel ${route.deviceChannel + 1}'),
    ];
  }

  // Both takes at once, and what they hold.
  List<Widget> _bothTakes({required bool canRecord}) => [
    if (_loop.isRecordingTakes)
      FilledButton(
        key: const Key('stop-takes'),
        onPressed: _loop.stopTakes,
        child: const Text('Stop the takes'),
      )
    else
      FilledButton(
        key: const Key('takes'),
        onPressed: canRecord ? () => _run(_recordTakes) : null,
        child: const Text('Record two takes'),
      ),
    if (_takes case final takes?) ...[
      const SizedBox(height: 8),
      TakesView(result: takes, channels: _takeChannels),
    ],
    const SizedBox(height: 16),
  ];

  @override
  Widget build(BuildContext context) {
    final isOpen = _loop.engine.isInputOpen;
    final canRecord = isOpen && !_busy;
    return Scaffold(
      appBar: AppBar(title: const Text('Loop-back')),
      // A column, not a lazy list: every control exists, also off screen.
      body: SingleChildScrollView(
        padding: const EdgeInsets.all(16),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            SwitchListTile(
              title: const Text('Null device'),
              subtitle: const Text('Its output comes back at its input'),
              value: _nullDevice,
              onChanged: _busy
                  ? null
                  : (value) => setState(() {
                      _disposeLoop();
                      _nullDevice = value;
                      _tone = false;
                      _takes = null;
                      _loop = _create();
                    }),
            ),
            ..._inputChoice(),
            SwitchListTile(
              title: const Text('Input'),
              value: isOpen,
              onChanged: _busy ? null : (value) => _run(() => _setInput(value)),
            ),
            SwitchListTile(
              title: const Text('Tone'),
              subtitle: const Text('Listen for a click when the input opens'),
              value: _tone,
              onChanged: (value) => setState(() => _loop.tone = _tone = value),
            ),
            ..._bothTakes(canRecord: canRecord),
            FilledButton(
              onPressed: canRecord
                  ? () => _run(() async => _describe(await _loop.recordClick()))
                  : null,
              child: const Text('Record the click'),
            ),
            const SizedBox(height: 16),
            Text('Threshold: ${_threshold.round()} dBFS'),
            Slider(
              min: -60,
              max: -12,
              divisions: 48,
              value: _threshold,
              onChanged: _busy
                  ? null
                  : (value) => setState(() => _threshold = value),
            ),
            FilledButton(
              onPressed: canRecord
                  ? () => _run(
                      () async => _describe(
                        await _loop.arm(
                          threshold: _threshold,
                          click: _nullDevice,
                        ),
                      ),
                    )
                  : null,
              child: const Text('Arm'),
            ),
            if (_loop.recorder.isArmed)
              TextButton(
                onPressed: _loop.recorder.cancel,
                child: const Text('Disarm'),
              ),
            const SizedBox(height: 16),
            for (final line in _busy ? const ['Waiting ...'] : _lines)
              Padding(
                padding: const EdgeInsets.only(bottom: 8),
                child: Text(line),
              ),
          ],
        ),
      ),
    );
  }
}

// #############################################################################
/// One of [values] to choose, by its name.
class _Choice<T> extends StatelessWidget {
  const _Choice({
    super.key,
    required this.label,
    required this.value,
    required this.values,
    required this.onChanged,
  });

  final String label;
  final T value;
  final Map<T, String> values;
  final ValueChanged<T>? onChanged;

  @override
  Widget build(BuildContext context) => InputDecorator(
    decoration: InputDecoration(labelText: label, border: InputBorder.none),
    child: DropdownButton<T>(
      isExpanded: true,
      // A device that is gone is no choice any more.
      value: values.containsKey(value) ? value : null,
      items: [
        for (final MapEntry(:key, :value) in values.entries)
          DropdownMenuItem(value: key, child: Text(value)),
      ],
      onChanged: onChanged == null ? null : (value) => onChanged!(value as T),
    ),
  );
}
