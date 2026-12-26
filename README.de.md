# aud_audio_file

[English](README.md) | Deutsch

[![CI](https://github.com/audaudio/aud_audio_file/actions/workflows/quick_check.yaml/badge.svg)](https://github.com/audaudio/aud_audio_file/actions/workflows/quick_check.yaml)

Audiodateien für die Audanika Audio Engine: Decoder, Disk-Streaming-Player, Recorder, Offline-Bounce.

Teil der Audanika Audio Engine; geplant in
[aud_audio_pm](https://github.com/audaudio/aud_audio_pm). Heute liest das
Paket FLAC- und WAV-Dateien als Float-Samples, schreibt FLAC-Dateien, beides
abseits des Isolates, das fragt, und nimmt Takes eines Graphen in FLAC-Dateien
auf. Player und Bounce sind geplant.

## Motivation

Die Audanika Audio Engine rendert Graphen aus Nodes; Audiodateien zu lesen
und zu schreiben ist ein Anliegen für sich. Eine App, die Aufnahmen
importiert, zeichnet, analysiert oder exportiert, braucht deren Samples in
Dart, ohne dass ihre Oberfläche ruckelt:

- Länge, Rate und Kanäle einer Datei, ohne sie zu dekodieren
- Jeden Teil einer Datei, oder die ganze Block für Block mit wenig Speicher
- Dateien mit 24 Bit, die Sample für Sample gleich zurückkommen
- Takes, die auf einem Frame der Engine beginnen und enden, mehrere Eingänge
  zugleich, oder mit dem Klang selbst und dem Moment davor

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
was ihre Sandbox sie lesen lässt. Eine App, die ein Mikrofon aufnimmt, braucht,
was der Stream ihres Eingangs braucht: `NSMicrophoneUsageDescription` auf iOS
und macOS, das Entitlement `com.apple.security.device.audio-input` in einer
macOS-App mit Sandbox, `RECORD_AUDIO` auf Android. [example](example) hat sie
alle.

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

### Takes aufnehmen

Der Knoten `aud.file.recorder` schreibt bis zu acht Busse eines Graphen in je
eine FLAC-Datei, 24 Bit in der Rate der Engine, alle vom selben Frame bis zum
selben Frame. `AudTakeRecorder` steuert ihn. Hier nimmt eine Engine von
[aud_audio](https://github.com/audaudio/aud_audio) ihren Eingang auf:

```dart
import 'package:aud_audio/aud_audio_ffi.dart';
import 'package:aud_audio_file/aud_audio_file_ffi.dart';

Future<void> main() async {
  final engine = AudEngine(
    config: const AudEngineConfig(inputChannels: 1),
    packages: [
      AudNativeNodePackage(
        AudAudioFilePackage.name,
        AudAudioFilePackage.register,
      ),
    ],
  )..prepare();
  final graph = engine.graph;
  final node = graph.createNode(
    AudFileRecorder.typeId,
    inputChannels: List.filled(AudFileRecorder.maxBuses, 1),
  );
  graph.transaction((tx) => tx.connect(graph.io, node));
  engine.start();
  await engine.session.requestPermission();
  await engine.openInput();

  final recorder = AudTakeRecorder(graph, node);
  final take = await recorder.record(
    files: ['voice.flac'], // one path per bus, null leaves a bus out
    start: graph.samplePosition + 4800,
    frames: 96000, // without it the take runs until `stop`
    shift: engine.roundTripFrames,
  );
  print(take); // status, frames, dropped frames; per bus peak and clipped
  engine.dispose();
}
```

- `shift` sagt, wie viel später ein Klang zurückkommt, als die Engine ihn
  spielte. Mit dem Rundweg der Engine ist ein Klang, der auf dem Frame `start`
  gespielt wurde, der erste der Datei
- `AudFileRecorder.trim(bus)` ist eine Verstärkung von 0 bis 60 dB vor der
  Datei; `limit` ist der Pegel, ab dem ein Sample als übersteuert zählt
- Das Future endet für jeden Take, sobald seine Dateien geschlossen sind.
  `AudTake.status` sagt, wie er endete: `complete`, `cancelled`, `overrun`,
  wenn Frames verloren gingen, `cut`, wenn der Stream abbrach, `failed`, wenn
  eine Datei nicht geschrieben werden konnte

`arm` wartet auf einen Klang, den niemand ankündigt, und behält die Zeit davor:

```dart
final taken = recorder.arm(
  files: ['tone.flac'],
  triggerBus: 0,
  threshold: -30, // dBFS behind the trim, -60 to -12
  preRollFrames: 9600, // up to half a second
  maxFrames: 480000, // `stop` ends the take earlier
);
recorder.triggered.listen((frame) => print('Sound at $frame'));
print((await taken).triggerFrame);
```

Der Pegel muss zuerst 50 ms lang 6 dB unter der Schwelle bleiben, damit ein
Ton, der schon klingt, nichts startet. Brummen oder ein Gleichanteil, der lauter
ist, lässt den Recorder ewig warten: Dann die Schwelle anheben. `cancel` und
`stop` entschärfen.

Jeder andere Host schickt dem Knoten die Nachrichten `/record`, `/arm`,
`/stop`, `/cancel` und `/report`; sie stehen in
[src/aud_audio_file.h](src/aud_audio_file.h).

### Der Versatz eines Geräts

Die Loop-back-Seite von `example/` spielt einen Klick, nimmt ihn über ein
Kabel vom Ausgang zum Eingang auf und zeigt, um wie viele Frames er neben
seinem Platz liegt, den gemeldeten Rundweg des Geräts abgezogen:

| Plattform | Gerät | Versatz in Frames |
| --- | --- | --- |
| Null-Gerät | Ausgang ist Eingang | 0 |
| iOS | nicht gemessen | |
| Android | nicht gemessen | |
| macOS | nicht gemessen | |
| Windows | nicht gemessen | |

Die Seite nimmt auch zwei Kanäle eines Eingangs gleichzeitig auf, je eine Datei
ab demselben Frame: Man wählt den Eingang und den Kanal jedes Takes, und sie
zeigt Pegel und Umriss beider untereinander. Auf dem Kanal des ersten Takes kommt
auch der Klick zurück.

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

Acht Busse werden zehn Minuten in Echtzeit ohne verlorenen Frame aufgenommen,
auf dem Null-Gerät eines Apple M5, während das Isolate neun Zehntel der Zeit
beschäftigt ist: `flutter test integration_test/long_take_test.dart
-d <device> --dart-define=MINUTES=10`.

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
- Ein Take endet, wenn der Stream abbricht - durch eine Unterbrechung, ein
  anderes Gerät oder eine andere Rate, einen Eingang, der öffnet oder schließt;
  die Datei behält, was davor kam
- Der Schreiber darf zwei Sekunden aufgehalten werden, bevor Frames verloren
  gehen
- Ein Vorlauf, der hinter `arm` zurückreicht, ist Stille
- Player und Bounce sind noch nicht umgesetzt

## Dokumentation

- [Blog](doc/de/blog) — ein Beitrag pro Änderung
- [Hinweise zu Drittanbietern](src/third_party/NOTICES.md) — libFLAC und
  dr_libs, ihre Versionen und Lizenzen
- [aud_audio_pm](https://github.com/audaudio/aud_audio_pm) — die Pläne und
  Entscheidungen der Audanika Audio Engine

## Status

Umgesetzt: FLAC und WAV lesen, FLAC schreiben, aufnehmen, auf macOS, iOS und
Android. Das Aufnehmen ist auf macOS mit dem Null-Gerät erprobt, nicht mit
einem Mikrofon. Windows und Linux sind geschrieben und nicht erprobt.

## Mitwirken

- Folge dem [Develop-Guide](doc/guides/develop-guide.md), dem
  [Code-Guide](doc/guides/code-guide.md) und dem
  [Test-Guide](doc/guides/test-guide.md)
- `dart test` führt alles aus; `node scripts/test-native.js` führt nur die
  nativen Tests aus, mit Address-, Undefined-Behaviour-, Realtime- und
  Thread-Sanitizer, und braucht Node.js und `clang++`
- `node scripts/check-notices.js` prüft die Hinweise zu Drittanbietern
- Die Bindings neu erzeugen mit `dart run ffigen --config ffigen.yaml`
- Das Beispiel löst sich zusammen mit dem Paket in einem Pub-Workspace
  auf, damit ein Upgrade des Pakets auch das Beispiel aktualisiert

## Lizenz

MIT — siehe [LICENSE](LICENSE).
