// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'dart:io';
import 'dart:isolate';

import 'package:code_assets/code_assets.dart';
import 'package:hooks/hooks.dart';
import 'package:logging/logging.dart';
import 'package:native_toolchain_c/native_toolchain_c.dart';

// Builds the reader and the writer together with the vendored decoders of
// dr_libs and the encoder of libFLAC: the sources in
// src/third_party/libflac/SOURCES.txt and the include directories in
// INCLUDES.txt, both relative to that directory. The sources mix C and C++,
// so no language standard is passed - the compiler picks the language by
// file extension - and the C++ runtime is linked explicitly. The header with
// the result codes comes from aud_audio_core, resolved through the package
// config. src/config/config.h configures libFLAC for the target.
void main(List<String> args) async {
  await build(args, (input, output) async {
    if (!input.config.buildCodeAssets) return;
    final packageName = input.packageName;
    final targetOS = input.config.code.targetOS;
    final android = targetOS == OS.android;
    final apple = targetOS == OS.iOS || targetOS == OS.macOS;
    final windows = targetOS == OS.windows;
    const libflac = 'src/third_party/libflac';
    final cbuilder = CBuilder.library(
      name: packageName,
      assetName: 'src/${packageName}_bindings_generated.dart',
      sources: [
        ...ownSources,
        ...await listOf(input.packageRoot, '$libflac/SOURCES.txt', libflac),
        // libFLAC opens files by UTF-8 names through it on Windows.
        if (windows) '$libflac/src/share/win_utf8_io/win_utf8_io.c',
      ],
      includes: [
        'src',
        'src/config',
        await packageSrcDirectory('aud_audio_core'),
        ...await listOf(input.packageRoot, '$libflac/INCLUDES.txt', libflac),
      ],
      language: Language.c,
      flags: [
        if (windows) ...['/EHsc', '/utf-8'] else '-fvisibility=hidden',
        if (android) ...[
          '-Wl,-z,max-page-size=16384',
          // The static C++ runtime stays inside the library.
          '-Wl,--exclude-libs,ALL',
          // Code nothing calls leaves the library.
          '-ffunction-sections',
          '-fdata-sections',
          '-Wl,--gc-sections',
          // A symbol the library leaves undefined fails the link, not the
          // load in the app.
          '-Wl,--no-undefined',
        ],
      ],
      defines: {
        'HAVE_CONFIG_H': null,
        'FLAC__NO_DLL': null,
        // M_PI in the C runtime of Windows.
        '_USE_MATH_DEFINES': null,
      },
      libraries: [
        if (android) ...['c++_static', 'c++abi', 'm'],
        if (apple) 'c++',
        if (targetOS == OS.linux) ...['stdc++', 'm'],
      ],
    );
    await cbuilder.run(
      input: input,
      output: output,
      logger: Logger('')
        ..level = Level.ALL
        ..onRecord.listen((record) => stdout.writeln(record.message)),
    );
  });
}

/// The package's own sources, relative to its root.
const List<String> ownSources = [
  'src/aud_audio_file.cpp',
  'src/aud_dr_libs.c',
  'src/aud_file_path.cpp',
  'src/aud_file_reader.cpp',
  'src/aud_file_recorder_node.cpp',
  'src/aud_file_take.cpp',
  'src/aud_file_writer.cpp',
];

/// The `src` directory of [package], resolved through the package config.
Future<String> packageSrcDirectory(String package) async {
  final lib = await Isolate.resolvePackageUri(Uri.parse('package:$package/'));
  if (lib == null) throw StateError('Package $package is not resolvable');
  return lib.resolve('../src/').toFilePath();
}

/// The non-empty lines of [file] under [packageRoot], prefixed with
/// [directory].
Future<List<String>> listOf(
  Uri packageRoot,
  String file,
  String directory,
) async {
  final lines = await File.fromUri(packageRoot.resolve(file)).readAsLines();
  return [
    for (final line in lines)
      if (line.trim().isNotEmpty) '$directory/${line.trim()}',
  ];
}
