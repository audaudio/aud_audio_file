# aud_audio_file

English | [Deutsch](README.de.md)

[![CI](https://github.com/audaudio/aud_audio_file/actions/workflows/quick_check.yaml/badge.svg)](https://github.com/audaudio/aud_audio_file/actions/workflows/quick_check.yaml)

Audio files for the Audanika Audio Engine: decoders, disk-streaming player, recorder, offline bounce.

Part of the Audanika Audio Engine; planned in
[aud_audio_pm](https://github.com/audaudio/aud_audio_pm). Today the package
reads FLAC and WAV files as float samples and writes FLAC files, off the
isolate that asks. The player, the recorder and the bounce are planned.

## Motivation

The Audanika Audio Engine renders graphs of nodes; reading and writing
audio files is a concern of its own. An app that imports, draws, analyses or
exports recordings needs their samples in Dart, without a stutter of its UI:

- The length, the rate and the channels of a file without decoding it
- Any part of a file, or all of it block by block in little memory
- Files with 24 bit that come back sample for sample

FLAC is read by dr_flac and written by libFLAC, WAV is read by dr_wav; all
three are built into the package and carry permissive licenses.

## Installation

The package is not published to pub.dev. Add it as a git dependency,
resolved by its version tag:

```yaml
dependencies:
  aud_audio_file:
    git:
      url: git@github.com:audaudio/aud_audio_file.git
      tag_pattern: "{{version}}"
    version: ^1.1.0
```

Then run `dart pub get`. The native library is built by the build hook of
the package when the app is built, with the C++ toolchain of the target:

| Platform | State | Needs |
| --- | --- | --- |
| macOS, iOS | built and tested on macOS, built for iOS | Xcode |
| Android | built for every ABI of an app | the NDK |
| Windows, Linux | written, not built yet | Visual Studio, clang or gcc |
| Web | compiles, every call throws an `UnsupportedError` | |

The package asks for no permission. On macOS and iOS an app reads what its
sandbox lets it read.

## Usage

```dart
import 'dart:math';
import 'dart:typed_data';

import 'package:aud_audio_file/aud_audio_file.dart';

Future<void> main() async {
  // Two seconds of a tone, written as FLAC with 24 bit
  final tone = Float32List.fromList([
    for (var i = 0; i < 96000; i++) 0.5 * sin(2 * pi * 440 * i / 48000),
  ]);
  await AudAudioFile.write(
    'tone.flac',
    AudAudioData(channels: [tone, tone], sampleRate: 48000),
  );

  // What the header tells
  print(await AudAudioFile.info('tone.flac'));

  // A tenth of a second from the middle
  final part = await AudAudioFile.read('tone.flac', start: 48000, frames: 4800);
  print('${part.channels.length} channels, ${part.frames} frames');

  // The peak of the file, with one block in memory at a time
  var peak = 0.0;
  await for (final block in AudAudioFile.blocks('tone.flac')) {
    for (final sample in block.channels.first) {
      peak = max(peak, sample.abs());
    }
  }
  print('peak ${peak.toStringAsFixed(2)}');
}
```

It prints:

```text
tone.flac: flac, 2 channels, 48000 Hz, 24 bit, 96000 frames
2 channels, 4800 frames
peak 0.50
```

A file that is written while its samples arrive, e.g. a take:

```dart
import 'dart:typed_data';

import 'package:aud_audio_file/aud_audio_file.dart';

Future<void> main() async {
  final writer = AudAudioFile.create(
    'take.flac',
    sampleRate: 44100,
    channels: 1,
    bitsPerSample: 16, // dithered, unless `dither` says otherwise
  );
  await writer.add([Float32List(1024)]);
  await writer.add([Float32List(1024)]);
  print((await writer.finish()).frames); // 2048; `cancel` deletes the file
}
```

What fails throws an `AudFileException` with the path and a code, e.g.
`AUD_ERROR_NOT_FOUND`, or `AUD_ERROR_FORMAT` for a file that is damaged or
cut off where it is read.

An app that reads many files does so on an isolate of its own, with the
synchronous calls of `package:aud_audio_file/aud_audio_file_ffi.dart`:
`AudAudioFileFfi.infoSync`, `readSync` and `writeSync`.

### The speed

An Apple M5 decodes FLAC on one thread, from opening the file to the last
sample in Dart, 3,300 times faster than real time for a decaying tone and
930 times for noise: ten seconds, stereo, 48 kHz, 24 bit, in 3 and 11 ms.
Phones and tablets are not measured yet. `AudFileBench` measures any file:

```dart
import 'package:aud_audio_file/testing.dart';

void main() => print(AudFileBench.decode('tone.flac'));
```

On a device: `flutter test integration_test/file_speed_test.dart -d <device>`
in `example/`, an app that writes a file, reads it and shows the speed.

## Limitations

- WAV is read with 16, 24 or 32 bit PCM and 32 bit float only, and not
  written; a 32-bit PCM sample loses what a float cannot hold
- FLAC is written with 16 or 24 bit and 1 to 8 channels
- Samples keep the rate of the file; nothing converts it
- Loops are read from WAV files, 8 at most, and not written
- A FLAC stream that does not state its length is decoded once to count it
- Files on disk only, not assets inside an APK
- Player, recorder and bounce are not implemented yet

## Documentation

- [Blog](doc/blog) — one post per change
- [Third-party notices](src/third_party/NOTICES.md) — libFLAC and dr_libs,
  their versions and licenses
- [aud_audio_pm](https://github.com/audaudio/aud_audio_pm) — the plans and
  decisions of the Audanika Audio Engine

## Status

Implemented: reading FLAC and WAV, writing FLAC, on macOS, iOS and Android.
Windows and Linux are written and not proven.

## Contributing

- Follow the [develop guide](doc/guides/develop-guide.md), the
  [code guide](doc/guides/code-guide.md) and the
  [test guide](doc/guides/test-guide.md)
- `dart test` runs everything; `node scripts/test-native.js` runs the native
  tests alone, with the address, the undefined behaviour and the thread
  sanitizer, and needs Node.js and `clang++`
- `node scripts/check-notices.js` checks the third-party notices
- Regenerate the bindings with `dart run ffigen --config ffigen.yaml`
- The example resolves together with the package in a pub workspace, so
  that upgrading the package upgrades the example too

## License

MIT — see [LICENSE](LICENSE).
