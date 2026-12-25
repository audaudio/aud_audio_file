// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

import 'dart:ffi';

import 'package:aud_audio_core/aud_audio_core.dart';
import 'package:aud_audio_core/aud_audio_core_bindings.dart' as core;

import 'aud_audio_file_bindings_generated.dart' as bindings;
import 'aud_file_exception.dart';

// #############################################################################
/// The registration of the package's node, `AudFileRecorder`, with an
/// engine.
///
/// ```dart
/// final engine = AudEngine(packages: [
///   AudNativeNodePackage(AudAudioFilePackage.name, AudAudioFilePackage.register),
/// ]);
/// ```
abstract final class AudAudioFilePackage {
  // ...........................................................................
  /// The name of the package, e.g. for an engine's package list.
  static const String name = 'aud_audio_file';

  // ...........................................................................
  /// The register function of the package,
  /// `aud_audio_file_register(const AudHostApi*)`, which an engine calls
  /// with its host api.
  static core.AudRegisterFunction get register =>
      Native.addressOf<NativeFunction<core.AudRegisterFunctionFunction>>(
        bindings.aud_audio_file_register,
      );

  /// Registers the node type with the engine behind [host], e.g.
  /// `AudGraphFfi.hostApi`; throws an [AudFileException] when the engine
  /// refuses it.
  static void registerWith(Pointer<core.AudHostApi> host) {
    final result = bindings.aud_audio_file_register(host);
    if (result == AUD_OK) return;
    throw AudFileException(
      result,
      'Could not register $name: ${AudAbi.resultName(result)}',
      '',
    );
  }
}
