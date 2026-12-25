// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'dart:async';
import 'dart:io';

import 'package:material_ui/material_ui.dart';

import 'loop_back.dart';

// #############################################################################
/// Opens the input, records the click it plays and shows the offset, or waits
/// for a sound.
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

  LoopBack _create() => LoopBack(nullDevice: _nullDevice, folder: _folder);

  @override
  void dispose() {
    _loop.dispose();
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

  @override
  Widget build(BuildContext context) {
    final isOpen = _loop.engine.isInputOpen;
    final canRecord = isOpen && !_busy;
    return Scaffold(
      appBar: AppBar(title: const Text('Loop-back')),
      body: ListView(
        padding: const EdgeInsets.all(16),
        children: [
          SwitchListTile(
            title: const Text('Null device'),
            subtitle: const Text('Its output comes back at its input'),
            value: _nullDevice,
            onChanged: _busy
                ? null
                : (value) => setState(() {
                    _loop.dispose();
                    _nullDevice = value;
                    _tone = false;
                    _loop = _create();
                  }),
          ),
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
    );
  }
}
