# aud_audio_file

[English](README.md) | Deutsch

[![CI](https://github.com/audaudio/aud_audio_file/actions/workflows/quick_check.yaml/badge.svg)](https://github.com/audaudio/aud_audio_file/actions/workflows/quick_check.yaml)

Audiodateien für die Audanika Audio Engine: Decoder, Disk-Streaming-Player, Recorder, Offline-Bounce.

Teil der Audanika Audio Engine; geplant in
[aud_audio_pm](https://github.com/audaudio/aud_audio_pm). Heute liest das
Paket FLAC- und WAV-Dateien als Float-Samples und schreibt FLAC-Dateien,
abseits des Isolates, das fragt. Player, Recorder und Bounce sind geplant.

## Motivation

Die Audanika Audio Engine rendert Graphen aus Nodes; Audiodateien zu lesen
und zu schreiben ist ein Anliegen für sich. Eine App, die Aufnahmen
importiert, zeichnet, analysiert oder exportiert, braucht deren Samples in
Dart, ohne dass ihre Oberfläche ruckelt:

- Länge, Rate und Kanäle einer Datei, ohne sie zu dekodieren
- Jeden Teil einer Datei, oder die ganze Block für Block mit wenig Speicher
- Dateien mit 24 Bit, die Sample für Sample gleich zurückkommen

FLAC liest dr_flac und schreibt libFLAC, WAV liest dr_wav; alle drei sind
in das Paket eingebaut und stehen unter freizügigen Lizenzen.

## Installation

Das Paket ist nicht auf pub.dev veröffentlicht. Füge es als
Git-Abhängigkeit hinzu, aufgelöst über seinen Versions-Tag:

```yaml
dependencies:
  aud_audio_file:
    git:
      url: git@github.com:audaudio/aud_audio_file.git
      tag_pattern: "{{version}}"
    version: ^1.1.0
```

Dann `dart pub get` ausführen. Die native Bibliothek baut der Build-Hook
des Pakets, wenn die App gebaut wird, mit der C++-Toolchain des Ziels:

| Plattform | Stand | Braucht |
| --- | --- | --- |
| macOS, iOS | auf macOS gebaut und getestet, für iOS gebaut | Xcode |
| Android | für jede ABI einer App gebaut | das NDK |
| Windows, Linux | geschrieben, noch nicht gebaut | Visual Studio, clang oder gcc |
| Web | kompiliert, jeder Aufruf wirft einen `UnsupportedError` | |

Das Paket verlangt keine Berechtigung. Auf macOS und iOS liest eine App,
was ihre Sandbox sie lesen lässt.

## Verwendung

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

Es gibt aus:

```text
tone.flac: flac, 2 channels, 48000 Hz, 24 bit, 96000 frames
2 channels, 4800 frames
peak 0.50
```

Eine Datei, die geschrieben wird, während ihre Samples eintreffen, z. B.
eine Aufnahme:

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

Was fehlschlägt, wirft eine `AudFileException` mit dem Pfad und einem Code,
z. B. `AUD_ERROR_NOT_FOUND`, oder `AUD_ERROR_FORMAT` für eine Datei, die an
der gelesenen Stelle beschädigt oder abgeschnitten ist.

Eine App, die viele Dateien liest, tut das auf einem eigenen Isolate, mit
den synchronen Aufrufen von `package:aud_audio_file/aud_audio_file_ffi.dart`:
`AudAudioFileFfi.infoSync`, `readSync` and `writeSync`.

### Die Geschwindigkeit

Ein Apple M5 dekodiert FLAC auf einem Thread, vom Öffnen der Datei bis zum
letzten Sample in Dart, 3.300-mal schneller als Echtzeit bei einem
ausklingenden Ton und 930-mal bei Rauschen: zehn Sekunden, stereo, 48 kHz,
24 Bit, in 3 und 11 ms. Handys und Tablets sind noch nicht gemessen.
`AudFileBench` misst jede Datei:

```dart
import 'package:aud_audio_file/testing.dart';

void main() => print(AudFileBench.decode('tone.flac'));
```

Auf einem Gerät: `flutter test integration_test/file_speed_test.dart -d <device>`
in `example/`, einer App, die eine Datei schreibt, liest und die
Geschwindigkeit zeigt.

## Grenzen

- WAV wird nur mit 16, 24 oder 32 Bit PCM und 32 Bit Float gelesen und
  nicht geschrieben; ein 32-Bit-PCM-Sample verliert, was ein Float nicht
  fasst
- FLAC wird mit 16 oder 24 Bit und 1 bis 8 Kanälen geschrieben
- Samples behalten die Rate der Datei; nichts wandelt sie um
- Loops werden aus WAV-Dateien gelesen, höchstens 8, und nicht geschrieben
- Ein FLAC-Strom, der seine Länge nicht nennt, wird zum Zählen einmal
  dekodiert
- Nur Dateien auf der Platte, keine Assets in einem APK
- Player, Recorder und Bounce sind noch nicht umgesetzt

## Dokumentation

- [Blog](doc/de/blog) — ein Beitrag pro Änderung
- [Hinweise zu Drittanbietern](src/third_party/NOTICES.md) — libFLAC und
  dr_libs, ihre Versionen und Lizenzen
- [aud_audio_pm](https://github.com/audaudio/aud_audio_pm) — die Pläne und
  Entscheidungen der Audanika Audio Engine

## Status

Umgesetzt: FLAC und WAV lesen, FLAC schreiben, auf macOS, iOS und Android.
Windows und Linux sind geschrieben und nicht erprobt.

## Mitwirken

- Folge dem [Develop-Guide](doc/guides/develop-guide.md), dem
  [Code-Guide](doc/guides/code-guide.md) und dem
  [Test-Guide](doc/guides/test-guide.md)
- `dart test` führt alles aus; `node scripts/test-native.js` führt nur die
  nativen Tests aus, mit Address-, Undefined-Behaviour- und
  Thread-Sanitizer, und braucht Node.js und `clang++`
- `node scripts/check-notices.js` prüft die Hinweise zu Drittanbietern
- Die Bindings neu erzeugen mit `dart run ffigen --config ffigen.yaml`
- Das Beispiel löst sich zusammen mit dem Paket in einem Pub-Workspace
  auf, damit ein Upgrade des Pakets auch das Beispiel aktualisiert

## Lizenz

MIT — siehe [LICENSE](LICENSE).
