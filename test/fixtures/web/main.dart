// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

// Compiled to JavaScript by test/web/web_compile_test.dart: the
// platform-neutral library must not reach dart:ffi.

// ignore_for_file: avoid_print

import 'package:aud_audio_file/aud_audio_file.dart';

Future<void> main() async {
  try {
    print(await AudAudioFile.info('a.flac'));
  } on UnsupportedError catch (error) {
    print('$error $audAudioFileVersion');
  }
}
