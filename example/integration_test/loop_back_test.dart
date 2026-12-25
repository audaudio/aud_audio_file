// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

// The click the loop-back plays is in the file where it was played, on the
// null device:
//
//   flutter test integration_test/loop_back_test.dart -d <device>

import 'dart:io';

import 'package:aud_audio_file_example/loop_back.dart';
import 'package:aud_audio_file_example/loop_back_page.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:integration_test/integration_test.dart';
import 'package:material_ui/material_ui.dart';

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

  testWidgets('the page shows the offset', (tester) async {
    await tester.pumpWidget(const MaterialApp(home: LoopBackPage()));
    Future<void> tapAndWait(Finder finder, Finder until) async {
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
    await tapAndWait(
      find.text('Record the click'),
      find.text('Offset: 0 frames'),
    );
    await tapAndWait(find.text('Arm'), find.textContaining('Pre-roll:'));
  });
}
