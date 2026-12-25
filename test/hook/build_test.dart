// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'dart:io';

import 'package:test/test.dart';

void main() {
  const root = 'src/third_party/libflac';

  List<String> lines(String name) => [
    for (final line in File('$root/$name').readAsLinesSync())
      if (line.trim().isNotEmpty && !line.startsWith('#')) line.trim(),
  ];

  group('the manifests of libFLAC', () {
    test('name sources that exist, each one once', () {
      final sources = lines('SOURCES.txt');
      expect(sources, isNotEmpty);
      expect(sources.toSet(), hasLength(sources.length));
      for (final source in sources) {
        expect(File('$root/$source').existsSync(), isTrue, reason: source);
      }
    });

    test('leave out no source that is vendored', () {
      final vendored = [
        for (final file in Directory(root).listSync(recursive: true))
          if (file is File && file.path.endsWith('.c'))
            file.path.replaceAll(r'\', '/').substring(root.length + 1),
      ];
      // The hook adds win_utf8_io.c on Windows only; the files of
      // `deduplication` are included by other sources.
      final others = vendored.where(
        (path) =>
            path.contains('win_utf8_io') || path.contains('/deduplication/'),
      );
      expect({...lines('SOURCES.txt'), ...others}, vendored.toSet());
    });

    test('name include directories that exist', () {
      final includes = lines('INCLUDES.txt');
      expect(includes, isNotEmpty);
      for (final include in includes) {
        expect(Directory('$root/$include').existsSync(), isTrue);
      }
    });
  });
}
