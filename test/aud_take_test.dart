// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'package:aud_audio_file/aud_audio_file.dart';
import 'package:aud_audio_file/src/aud_audio_file_bindings_generated.dart';
import 'package:test/test.dart';

void main() {
  group('AudTakeStatus', () {
    test('fromCode() reads the codes of the recorder', () {
      expect({
        for (final code in [
          AUD_FILE_TAKE_COMPLETE,
          AUD_FILE_TAKE_CANCELLED,
          AUD_FILE_TAKE_OVERRUN,
          AUD_FILE_TAKE_CUT,
          AUD_FILE_TAKE_FAILED,
        ])
          AudTakeStatus.fromCode(code),
      }, AudTakeStatus.values.toSet());
      expect(
        AudTakeStatus.fromCode(AUD_FILE_TAKE_OVERRUN),
        AudTakeStatus.overrun,
      );
      expect(AudTakeStatus.fromCode(99), AudTakeStatus.failed);
      expect(AudTakeStatus.fromCode(-1), AudTakeStatus.failed);
    });
  });

  group('AudTake', () {
    const bus = AudTakeBus(bus: 1, file: 'b.flac', peak: 0.5, clipped: 3);

    test('isComplete only when nothing is missing', () {
      for (final status in AudTakeStatus.values) {
        final take = AudTake(start: 5, frames: 10, status: status);
        expect(take.isComplete, status == AudTakeStatus.complete);
        expect(take.droppedFrames, 0);
        expect(take.buses, isEmpty);
      }
    });

    test('toString() tells what there is', () {
      const take = AudTake(
        start: 5,
        frames: 10,
        status: AudTakeStatus.overrun,
        droppedFrames: 2,
        buses: [bus],
      );
      expect(
        take.toString(),
        'AudTake(overrun, 10 frames from 5, 2 dropped, '
        '[AudTakeBus(1, b.flac, peak 0.5, 3 clipped)])',
      );
    });
  });
}
