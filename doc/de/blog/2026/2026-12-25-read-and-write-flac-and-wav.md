<!--
@license
Copyright (c) Audanika. All Rights Reserved.

Use of this source code is governed by terms that can be
found in the LICENSE file in the root of this package.
-->

# FLAC und WAV lesen und schreiben

## Motivation

- Das Paket war die Vorlage: zwei Funktionen, die Zahlen addieren, und eine
  README, nach der nichts umgesetzt war.
- Eine App, die Aufnahmen importiert, zeichnet oder exportiert, braucht deren
  Samples in Dart, mit unversehrten 24 Bit und ohne Ruckeln der Oberfläche.

## Strategie

- Dekodieren mit dr_flac und dr_wav, kodieren mit libFLAC; alle drei sind
  freizügig lizenziert und werden vom Build-Hook kompiliert.
- Darüber eine C-API mit Float-Puffern je Kanal und den Ergebniscodes von
  `aud_abi.h`.
- Eine Dart-API aus Futures und Streams auf Hilfs-Isolates, daneben die
  synchronen Aufrufe für Apps mit einem eigenen Isolate.
- Fürs Web kompilieren, wo jeder Aufruf einen `UnsupportedError` wirft.

## Die Codecs

- libFLAC 1.5.0 liegt als die Dateien bei, die ein Linker zum Kodieren nimmt,
  ermittelt auf arm64 und x86-64; `SOURCES.txt` listet sie, ein Test prüft
  die Liste.
- Eine eigene `config.h` liest den Compiler statt einer generierten Datei.
- Die Hinweise nennen Versionen, Lizenzen und Änderungen, ein Skript prüft
  sie.

## Der Reader

- Die ersten vier Bytes entscheiden über das Format, nicht der Dateiname.
- Ein Bereich beginnt bei jedem Frame; hinter dem Ende gibt es, was da ist.
- dr_flac überspringt einen Block mit falscher Prüfsumme, und alle Samples
  dahinter verschieben sich. Der Reader bemerkt das und meldet den Schaden.
- Ein FLAC-Strom, der seine Länge nicht nennt, wird beim Öffnen einmal
  gezählt. Die Zahl bekommt auch der Decoder: Ohne sie landete jeder Sprung
  beim ersten Frame.
- WAV-Dateien nennen die Loops des Chunks `smpl`.

## Der Writer

- Samples mit 24 Bit kommen Bit für Bit zurück; 16 Bit wird gedithert, wenn
  der Aufrufer es nicht abschaltet. Das Rauschen hat einen festen Startwert,
  gleiche Eingabe gibt also die gleiche Datei.
- Argumente werden geprüft, bevor die Datei geöffnet wird: Eine falsche
  Bittiefe zerstört keine vorhandene Datei.
- Blöcke werden in der Reihenfolge der Aufrufe geschrieben, mit oder ohne
  `await`; `cancel` löscht die Datei.

## Nachweis

- Native Tests mit Address-, Undefined-Behaviour- und Thread-Sanitizer;
  Dart-Tests über dieselbe Bibliothek.
- `afconvert` von macOS liest eine hier geschriebene Datei Sample für Sample,
  und eine von ihm geschriebene Datei wird hier gelesen.
- Ein Apple M5 dekodiert zehn Sekunden in 3 bis 11 ms, 930- bis 3.300-mal
  schneller als Echtzeit.
- Das Beispiel baut für macOS, iOS und Android.

## Inkompatibel

- `sum` und `sumAsync` der Vorlage sind weg.

## Offene Punkte

- Windows und Linux sind geschrieben und noch nicht gebaut.
- Die Geschwindigkeit auf Handys und Tablets; `example/integration_test`
  misst sie.
- Der Player, der von der Platte streamt, der Recorder und der
  Offline-Bounce.
