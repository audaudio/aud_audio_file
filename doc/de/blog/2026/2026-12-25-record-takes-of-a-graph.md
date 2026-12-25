<!--
@license
Copyright (c) Audanika. All Rights Reserved.

Use of this source code is governed by terms that can be
found in the LICENSE file in the root of this package.
-->

# Takes eines Graphen in FLAC-Dateien aufnehmen

## Motivation

- Das Paket schrieb eine FLAC-Datei aus Samples, die schon da waren. Was durch
  einen Graphen läuft, kam nur über Dart in eine Datei, mit Lücken, und niemand
  konnte sagen, welcher Frame der Datei welcher Moment war.
- Einen Ton von Hand kündigt niemand an. Ein Recorder, der auf Zuruf startet,
  verliert seinen Anfang.

## Strategie

- Ein Knoten, `aud.file.recorder`, der die Frames dort nimmt, wo sie genau sind,
  auf dem Audio-Thread, und ein eigener Thread, der sie kodiert und schreibt.
- Ein Anfang und ein Ende für bis zu acht Busse, als Sample-Positionen.
- `AudTakeRecorder` in Dart, dessen Future endet, wenn die Dateien geschlossen
  sind, gleich wie der Take endete.

## Der Knoten

- Die Dateien entstehen, wenn sie gesetzt werden, nicht wenn der Take beginnt:
  Ein Pfad, der nicht geht, scheitert sofort, und der Audio-Thread wartet nie
  auf eine Platte.
- Zwischen den beiden Threads liegt ein Ring von zwei Sekunden je Bus. Was
  keinen Platz findet, ist Stille in der Datei und eine Zahl im Bericht; die
  Frames dahinter bleiben an ihrem Platz.
- Ein Trim von 0 bis 60 dB je Bus sitzt vor der Datei, dem Spitzenwert und der
  Zahl der übersteuerten Samples.
- `shift` verschiebt den Take um die Zeit, die ein Klang zurück zum Eingang
  braucht.
- Ein Sprung der Uhr, eine neue Rate oder das Ende der Engine schneidet den Take
  ab: Die Datei behält, was davor kam, und der Bericht sagt es.

## Scharf gestellt

- `arm` vergleicht jedes Sample eines Busses mit einer Schwelle und beginnt alle
  Busse auf demselben Frame, bis zu eine halbe Sekunde davor.
- Der Ring ist der Vorlauf. Solange der Knoten scharf ist, überschreibt ihn der
  Audio-Thread immer wieder, und der Schreib-Thread lässt ihn in Ruhe; ein
  atomarer Schreibzugriff übergibt ihn.
- Der Pegel muss zuerst 50 ms lang 6 dB tiefer liegen. Ein einzelnes Sample sagt
  nichts, denn jeder Ton geht durch null.

## Nachweis

- 63 native Tests unter Address-, Undefined-Behaviour-, Realtime- und
  Thread-Sanitizer; 87 Tests in Dart, die jede Zeile von `lib/` abdecken.
- Mit einer Engine auf dem Null-Gerät steht ein Klick, der auf einem Frame
  gespielt wurde, in der Datei auf diesem Frame, bei Puffern von 128, 256 und
  480 Frames.
- Zehn Minuten in Echtzeit, acht Busse, ein Isolate, das neun Zehntel der Zeit
  beschäftigt ist: kein Frame verloren.
- Das Beispiel hat eine Loop-back-Seite, die den Versatz zeigt, 0 auf dem
  Null-Gerät.

## Offene Punkte

- Der Versatz echter Geräte, mit einem Kabel gemessen: Die Tabelle im README ist
  leer.
- Windows und Linux sind geschrieben und noch nicht gebaut.
