// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'dart:io';
import 'dart:isolate';
import 'dart:math';
import 'dart:typed_data';

import 'package:aud_audio_file/aud_audio_file.dart';
import 'package:aud_audio_file/testing.dart';
import 'package:material_ui/material_ui.dart';

import 'loop_back_page.dart';

void main() => runApp(const FileApp());

// #############################################################################
/// Ten seconds of a decaying chord with a little noise, stereo, at 48 kHz.
AudAudioData chord() {
  const sampleRate = 48000.0;
  final random = Random(1);
  Float32List channel(double detune) => Float32List.fromList([
    for (var i = 0; i < 10 * sampleRate; i++)
      exp(-i / sampleRate / 3) *
          (0.001 * (random.nextDouble() - 0.5) +
              [220.0, 277.2, 329.6].fold(
                0.0,
                (sum, hz) =>
                    sum + 0.2 * sin(2 * pi * hz * detune * i / sampleRate),
              )),
  ]);
  return AudAudioData(
    channels: [channel(1), channel(1.002)],
    sampleRate: sampleRate,
  );
}

/// Writes the chord to [folder], reads it, measures the decoder and writes
/// what was read once more; returns a line for each step.
Future<List<String>> runFileDemo(Directory folder) async {
  final path = '${folder.path}/chord.flac';
  final info = await AudAudioFile.write(path, await Isolate.run(chord));
  final speed = await Isolate.run(() => AudFileBench.decode(path));
  final data = await AudAudioFile.read(path);
  final copy = await AudAudioFile.write(
    '${folder.path}/copy.flac',
    data,
    compression: 8,
  );
  return [
    '${info.format.name}, ${info.channels} channels, '
        '${info.sampleRate.round()} Hz, ${info.bitsPerSample} bit, '
        '${info.duration.inSeconds} s',
    '${File(path).lengthSync()} bytes at compression 5',
    '${File(copy.path).lengthSync()} bytes at compression 8',
    'Decoded ${speed.realTimeFactor.round()} times faster than real time',
  ];
}

// #############################################################################
/// Shows what [runFileDemo] reports, and leads to the loop-back.
class FileApp extends StatefulWidget {
  /// Creates the app.
  const FileApp({super.key});

  @override
  State<FileApp> createState() => _FileAppState();
}

class _FileAppState extends State<FileApp> {
  late final Future<List<String>> _report = runFileDemo(
    Directory.systemTemp.createTempSync('aud_audio_file_example_'),
  );

  @override
  Widget build(BuildContext context) => MaterialApp(
    home: Scaffold(
      appBar: AppBar(title: const Text('aud_audio_file')),
      body: FutureBuilder(
        future: _report,
        builder: (context, snapshot) => ListView(
          padding: const EdgeInsets.all(16),
          children: [
            if (snapshot.hasError) Text('${snapshot.error}'),
            if (!snapshot.hasData && !snapshot.hasError)
              const Text('Writing and reading a file ...'),
            for (final line in snapshot.data ?? const <String>[])
              Padding(
                padding: const EdgeInsets.only(bottom: 8),
                child: Text(line),
              ),
            FilledButton(
              onPressed: () => Navigator.of(context).push(
                MaterialPageRoute<void>(builder: (_) => const LoopBackPage()),
              ),
              child: const Text('Loop-back'),
            ),
          ],
        ),
      ),
    ),
  );
}
