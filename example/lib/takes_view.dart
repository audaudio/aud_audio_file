// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'dart:math';

import 'package:material_ui/material_ui.dart';

import 'loop_back.dart';

// #############################################################################
/// The takes of [LoopBack.recordTakes] below each other: the level of each and
/// its outline. All outlines have the same scale, so what one input hears of
/// the other shows.
class TakesView extends StatelessWidget {
  /// Shows [result], whose takes were recorded from [channels], from 0.
  const TakesView({super.key, required this.result, required this.channels});

  /// What was recorded.
  final TakesResult result;

  /// The channel of the input behind each take, from 0.
  final List<int> channels;

  /// The level of [peak] in dBFS.
  static String level(double peak) => peak > 0
      ? '${(20 * log(peak) / ln10).toStringAsFixed(1)} dBFS'
      : 'silent';

  @override
  Widget build(BuildContext context) {
    final TakesResult(:take, :outlines) = result;
    final loudest = outlines.expand((outline) => outline).fold(0.0, max);
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        Text(
          'Both from frame ${take.start} on, ${take.frames} frames, '
          '${take.droppedFrames} dropped, ${take.status.name}',
        ),
        for (final (index, bus) in take.buses.indexed) ...[
          const SizedBox(height: 8),
          Text(
            'Take ${bus.bus + 1}, channel ${channels[bus.bus] + 1}: '
            '${level(bus.peak)}, ${bus.clipped} clipped',
          ),
          SizedBox(
            height: 64,
            child: CustomPaint(
              painter: _OutlinePainter(
                outline: outlines[index],
                loudest: loudest,
                color: Theme.of(context).colorScheme.primary,
              ),
            ),
          ),
          SelectableText(bus.file),
        ],
      ],
    );
  }
}

// #############################################################################
class _OutlinePainter extends CustomPainter {
  const _OutlinePainter({
    required this.outline,
    required this.loudest,
    required this.color,
  });

  final List<double> outline;
  final double loudest;
  final Color color;

  @override
  void paint(Canvas canvas, Size size) {
    // Without smoothed edges, which would show between the columns.
    final paint = Paint()
      ..color = color
      ..isAntiAlias = false;
    final width = size.width / outline.length;
    final middle = size.height / 2;
    for (final (column, peak) in outline.indexed) {
      // Silence is a thin line.
      final height = max(1.0, loudest > 0 ? peak / loudest * size.height : 0.0);
      canvas.drawRect(
        Rect.fromLTWH(column * width, middle - height / 2, width, height),
        paint,
      );
    }
  }

  @override
  bool shouldRepaint(_OutlinePainter old) =>
      old.outline != outline || old.loudest != loudest || old.color != color;
}
