<!--
@license
Copyright (c) Audanika. All Rights Reserved.

Use of this source code is governed by terms that can be
found in the LICENSE file in the root of this package.
-->

# Im Beispiel zwei Kanäle eines Eingangs aufnehmen

## Motivation

- Der Rekorder schreibt mehrere Busse eines Graphen in je eine Datei, ab
  demselben Frame. Mit einem Audio-Interface heißt das: zwei Menschen an zwei
  Mikrofonen, zwei Dateien.
- Das Beispiel nahm einen Kanal des Standardeingangs auf; von Hand konnte das
  also niemand ausprobieren.

## Strategie

- Die Loop-back-Seite erweitern, statt eine weitere zu bauen: Engine, Rekorder
  und Klick sind dort schon da.
- Das Null-Gerät auf jedem Kanal einen anderen Ton spielen lassen, damit ein
  Test sagen kann, welchen Kanal eine Datei enthält.
- Beide Takes im selben Maßstab zeigen, damit man sieht, wenn ein Klang von
  einem Kanal in den anderen übergeht.

## Den Eingang wählen

- Die Seite listet die Eingänge mit der Zahl ihrer Kanäle, neben dem Standard
  des Systems. Kommt oder geht ein Gerät, ändert sich die Liste sofort.
- Jeder Take hat einen eigenen Kanal; beide dürfen denselben aufnehmen.
- Ein Kanal, den der Eingang nicht hat, bleibt gewählt, und die Seite sagt, dass
  er fehlt. Sein Take ist still und stammt nicht von woanders.
- Der Klick des Loop-backs kommt auf dem Kanal des ersten Takes zurück.

## Die Takes

- Ein Rekorder nimmt beide Kanäle in einem Take auf, darum beginnen und enden
  beide Dateien mit demselben Frame.
- Die Seite zeigt Pegel, übersteuerte Samples und Umriss jedes Takes, und wo die
  Datei liegt.
- Der Umriss wird aus der Datei gelesen, nicht aus dem Graphen: Man sieht, was
  geschrieben wurde.

## Aktualisierte Abhängigkeiten

- `aud_audio` 1.2.0 wählt einen Eingang, während die Engine spielt, und ordnet
  seine Kanäle den Eingangsbussen des Graphen zu.
- `aud_audio_graph` 1.2.0 bringt den Pan, der je einen Ton auf jeden Kanal des
  Null-Geräts legt.

## Nachweis

- `loop_back_test.dart` nimmt beide Kanäle auf, gerade und vertauscht. In jeder
  Datei ist der Ton ihres Kanals lauter als 0,05, der andere bleibt unter
  0,0001.
- Derselbe Test wählt einen Kanal auf der Seite und nimmt mit den Knöpfen auf.

## Offene Punkte

- Ein Audio-Interface wurde noch nicht probiert, nur das Null-Gerät mit seinen
  zwei Kanälen.
- Die Takes werden gezeigt, nicht abgespielt: Für Dateien gibt es in einem
  Graphen noch keinen Player.
