// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

// The click the loop-back plays is in the file where it was played, and two
// takes hold the channel of the input they were given, on the null device:
//
//   flutter test integration_test/loop_back_test.dart -d <device>

import 'dart:io';
import 'dart:math';
import 'dart:typed_data';

import 'package:aud_audio_file/aud_audio_file.dart';
import 'package:aud_audio_file_example/loop_back.dart';
import 'package:aud_audio_file_example/loop_back_page.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:integration_test/integration_test.dart';
import 'package:material_ui/material_ui.dart';

/// How loud [frequency] is in the middle of [samples], as the amplitude of a
/// sine.
double amplitudeOf(double frequency, Float32List samples, double sampleRate) {
  // Half a second: whole periods of the tones.
  final frames = sampleRate ~/ 2;
  final from = (samples.length - frames) ~/ 2;
  var (re, im) = (0.0, 0.0);
  for (var i = 0; i < frames; i++) {
    final phase = 2 * pi * frequency * i / sampleRate;
    re += samples[from + i] * cos(phase);
    im += samples[from + i] * sin(phase);
  }
  return 2 * sqrt(re * re + im * im) / frames;
}

void main() {
  IntegrationTestWidgetsFlutterBinding.ensureInitialized();

  testWidgets('the click is at its place', (tester) async {
    await tester.runAsync(() async {
      final folder = Directory.systemTemp.createTempSync('loop_back_test_');
      final loop = LoopBack(nullDevice: true, folder: folder);
      try {
        await loop.openInput();
        final click = await loop.recordClick();
        expect(click.take.isComplete, isTrue);
        expect(click.offset, 0);
        final armed = await loop.arm(threshold: -30, click: true);
        expect(armed.take.isComplete, isTrue);
        expect(armed.offset, 0);
        expect(armed.soundFrame, loop.graph.sampleRate ~/ 5);
      } finally {
        loop.dispose();
        folder.deleteSync(recursive: true);
      }
    });
  });

  testWidgets('two takes hold a channel each', (tester) async {
    await tester.runAsync(() async {
      final folder = Directory.systemTemp.createTempSync('loop_back_test_');
      final loop = LoopBack(nullDevice: true, folder: folder);
      try {
        await loop.openInput();
        for (final channels in const [
          [0, 1],
          [1, 0],
        ]) {
          for (final (take, channel) in channels.indexed) {
            loop.setChannel(take, channel);
          }
          expect(loop.channels, channels);
          final taken = loop.recordTakes();
          expect(loop.isRecordingTakes, isTrue);
          await Future<void>.delayed(const Duration(milliseconds: 1500));
          loop.stopTakes();
          final TakesResult(:take, :outlines) = await taken;
          expect(loop.isRecordingTakes, isFalse);
          expect(take.isComplete, isTrue);
          expect(take.buses, hasLength(LoopBack.takes));
          for (final (index, bus) in take.buses.indexed) {
            final data = await AudAudioFile.read(bus.file);
            // One take, so both files begin and end with the same frame.
            expect(data.frames, take.frames);
            expect(outlines[index].reduce(max), closeTo(bus.peak, 1e-3));
            for (final (tone, hz) in LoopBack.testFrequencies.indexed) {
              expect(
                amplitudeOf(hz, data.channels.single, data.sampleRate),
                tone == channels[index] ? greaterThan(0.05) : lessThan(1e-4),
                reason: 'take ${index + 1} at $hz Hz, channels $channels',
              );
            }
          }
        }
        // A channel the input does not have is silent, and the routing says so.
        loop.setChannel(1, 7);
        await Future<void>.delayed(const Duration(milliseconds: 100));
        expect(loop.engine.routing.missingInputs.single.deviceChannel, 7);
      } finally {
        loop.dispose();
        folder.deleteSync(recursive: true);
      }
    });
  });

  testWidgets('the page shows the offset and the takes', (tester) async {
    await tester.pumpWidget(const MaterialApp(home: LoopBackPage()));
    Future<void> tapAndWait(Finder finder, Finder until) async {
      await tester.ensureVisible(finder);
      await tester.pump();
      await tester.tap(finder);
      for (var i = 0; i < 100 && until.evaluate().isEmpty; i++) {
        await tester.pump(const Duration(milliseconds: 50));
      }
      expect(until, findsWidgets);
    }

    await tapAndWait(
      find.text('Input'),
      find.byWidgetPredicate((w) => w is FilledButton && w.onPressed != null),
    );
    // Both takes from the second channel, chosen on the page.
    await tapAndWait(
      find.byKey(const Key('channel1')),
      find.text('Channel 2').hitTestable(),
    );
    await tester.pumpAndSettle();
    await tester.tap(find.text('Channel 2').hitTestable().last);
    await tester.pumpAndSettle();
    await tapAndWait(
      find.byKey(const Key('takes')),
      find.byKey(const Key('stop-takes')),
    );
    await tester.pump(const Duration(milliseconds: 500));
    await tapAndWait(
      find.byKey(const Key('stop-takes')),
      find.textContaining('Take 1, channel 2: -'),
    );
    expect(find.textContaining('Take 2, channel 2: -'), findsOneWidget);
    await tapAndWait(
      find.text('Record the click'),
      find.text('Offset: 0 frames'),
    );
    await tapAndWait(find.text('Arm'), find.textContaining('Pre-roll:'));
  });
}
